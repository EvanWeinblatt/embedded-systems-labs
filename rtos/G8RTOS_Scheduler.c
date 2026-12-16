#include "../G8RTOS_Scheduler.h"
#include "../G8RTOS_CriticalSection.h"
#include <stddef.h>
#include <string.h>
#include "inc/hw_types.h"
#include "inc/hw_ints.h"
#include "inc/hw_nvic.h"
#include "driverlib/systick.h"
#include "driverlib/sysctl.h"
#include "driverlib/interrupt.h"

static tcb_t threadControlBlocks[MAX_THREADS];
__attribute__((aligned(8))) static uint32_t threadStacks[MAX_THREADS][STACKSIZE];
static ptcb_t pthreadControlBlocks[MAX_PTHREADS];
static tcb_t *firstThread;
static uint32_t NumberOfThreads, NumberOfPThreads, nextID;
static bool launched;
volatile uint32_t SystemTime;
tcb_t *CurrentlyRunningThread;
extern void (*const g_pfnVectors[])(void);
// TM4C123 has 155 vector entries; 1024-byte alignment satisfies VTOR alignment.
__attribute__((section(".vtable"), aligned(1024)))
static uintptr_t ramVectors[155];

static uint32_t ExceptionNumber(void)
{
    uint32_t value;
    __asm volatile("mrs %0, ipsr" : "=r"(value));
    return value;
}

static void ThreadReturned(void)
{
    (void)G8RTOS_KillSelf();
    while (1) { __asm volatile("wfi"); }
}

static void InitSysTick(void)
{
    SysTickDisable();
    SysTickIntDisable();
    // Derive the 1 ms tick from the application's clock setting.
    SysTickPeriodSet(SysCtlClockGet() / 1000U);
    HWREG(NVIC_ST_CURRENT) = 0;
    IntPrioritySet(FAULT_SYSTICK, OSINT_PRIORITY << 5);
    IntPrioritySet(FAULT_PENDSV, OSINT_PRIORITY << 5);
    SysTickIntEnable();
    SysTickEnable();
}

void G8RTOS_Init(void)
{
    int32_t state = StartCriticalSection();
    SysTickDisable();
    SysTickIntDisable();
    HWREG(NVIC_INT_CTRL) = NVIC_INT_CTRL_PENDSTCLR | NVIC_INT_CTRL_UNPEND_SV;
    memset(threadControlBlocks, 0, sizeof(threadControlBlocks));
    memset(pthreadControlBlocks, 0, sizeof(pthreadControlBlocks));
    // Copy the vectors to writable RAM before installing new GPIO handlers.
    for (uint32_t i = 0; i < 155; ++i) ramVectors[i] = (uintptr_t)g_pfnVectors[i];
    HWREG(NVIC_VTABLE) = (uintptr_t)ramVectors;
    __asm volatile("dsb\n isb" ::: "memory");
    SystemTime = NumberOfThreads = NumberOfPThreads = 0;
    nextID = 1;
    firstThread = CurrentlyRunningThread = NULL;
    launched = false;
    EndCriticalSection(state);
}

int32_t G8RTOS_Launch(void)
{
    int32_t state = StartCriticalSection();
    if (NumberOfThreads == 0 || launched) {
        EndCriticalSection(state);
        return NumberOfThreads == 0 ? NO_THREADS_SCHEDULED : INVALID_CONTEXT;
    }
    CurrentlyRunningThread = firstThread;
    G8RTOS_Scheduler();
    launched = true;
    InitSysTick();
    G8RTOS_Start();
    return NO_ERROR;
}

void G8RTOS_Scheduler(void)
{
    tcb_t *candidate = CurrentlyRunningThread->isAlive ?
                       CurrentlyRunningThread->nextTCB : firstThread;
    tcb_t *best = NULL;
    // Start after the current thread so equal-priority threads get turns.
    for (uint32_t i = 0; i < NumberOfThreads; ++i, candidate = candidate->nextTCB) {
        // Only ready threads compete; the smallest priority value wins.
        if (candidate->isAlive && !candidate->blocked && !candidate->asleep &&
            (best == NULL || candidate->priority < best->priority)) best = candidate;
    }
    // Every application must keep an always-ready idle thread at priority 255.
    while (best == NULL) { }
    CurrentlyRunningThread = best;
}

void G8RTOS_Yield(void)
{
    // Request a switch. PendSV saves/restores registers and calls the scheduler.
    HWREG(NVIC_INT_CTRL) = NVIC_INT_CTRL_PEND_SV;
    __asm volatile("dsb\n isb" ::: "memory");
}

void G8RTOS_Sleep(uint32_t durationMS)
{
    int32_t state = StartCriticalSection();
    if (durationMS != 0) {
        if (durationMS > INT32_MAX) durationMS = INT32_MAX;
        // Store the wake deadline, not a countdown that needs updating every tick.
        CurrentlyRunningThread->sleepCount = SystemTime + durationMS;
        CurrentlyRunningThread->asleep = true;
    }
    G8RTOS_Yield();
    EndCriticalSection(state);
}
void sleep(uint32_t durationMS) { G8RTOS_Sleep(durationMS); }

static threadID_t AllocateID(void)
{
    bool used;
    threadID_t id;
    do {
        if (nextID > INT32_MAX) nextID = 1;
        id = (threadID_t)nextID++;
        used = false;
        for (uint32_t i = 0; i < MAX_THREADS; ++i)
            if (threadControlBlocks[i].isAlive && threadControlBlocks[i].ThreadID == id)
                used = true;
    } while (used);
    return id;
}

sched_ErrCode_t G8RTOS_AddThread(void (*threadToAdd)(void), uint8_t priority, const char *name)
{
    int32_t state = StartCriticalSection();
    uint32_t slot;
    if (!threadToAdd || !name) { EndCriticalSection(state); return INVALID_ARGUMENT; }
    for (slot = 0; slot < MAX_THREADS; ++slot) {
        // A self-killed thread's stack is still in use until PendSV switches away.
        if (!threadControlBlocks[slot].isAlive &&
            &threadControlBlocks[slot] != CurrentlyRunningThread) break;
    }
    if (slot == MAX_THREADS) { EndCriticalSection(state); return THREAD_LIMIT_REACHED; }
    tcb_t *thread = &threadControlBlocks[slot];
    uint32_t *frame = &threadStacks[slot][STACKSIZE - 18];
    memset(frame, 0, 18 * sizeof(*frame));
    frame[1] = 0xFFFFFFF9U; // MSP, thread mode, basic exception frame.
    // Initial LR, PC and xPSR: where to return, where to start, and Thumb state.
    frame[15] = (uintptr_t)ThreadReturned;
    frame[16] = (uintptr_t)threadToAdd;
    frame[17] = THUMBBIT;
    thread->stackPointer = frame;
    thread->blocked = NULL;
    thread->sleepCount = 0;
    thread->asleep = false;
    thread->priority = priority;
    // Reusing a stack slot must not reuse the old thread's ID.
    thread->ThreadID = AllocateID();
    strncpy(thread->threadName, name, MAX_NAME_LENGTH - 1);
    thread->threadName[MAX_NAME_LENGTH - 1] = '\0';
    thread->isAlive = true;
    if (NumberOfThreads == 0) {
        firstThread = thread;
        thread->nextTCB = thread->previousTCB = thread;
    } else {
        thread->nextTCB = firstThread;
        thread->previousTCB = firstThread->previousTCB;
        firstThread->previousTCB->nextTCB = thread;
        firstThread->previousTCB = thread;
    }
    ++NumberOfThreads;
    if (launched && priority < CurrentlyRunningThread->priority) G8RTOS_Yield();
    EndCriticalSection(state);
    return NO_ERROR;
}

sched_ErrCode_t G8RTOS_KillThread(threadID_t id)
{
    int32_t state = StartCriticalSection();
    tcb_t *thread = firstThread;
    uint32_t i;
    for (i = 0; i < NumberOfThreads; ++i, thread = thread->nextTCB)
        if (thread->ThreadID == id) break;
    if (i == NumberOfThreads) { EndCriticalSection(state); return THREAD_DOES_NOT_EXIST; }
    if (NumberOfThreads == 1) { EndCriticalSection(state); return CANNOT_KILL_LAST_THREAD; }
    // Cancel this thread's outstanding wait before removing it from the list.
    if (thread->blocked) { ++*thread->blocked; thread->blocked = NULL; }
    // Join the neighbors together; neither should point at the removed thread.
    thread->previousTCB->nextTCB = thread->nextTCB;
    thread->nextTCB->previousTCB = thread->previousTCB;
    if (firstThread == thread) firstThread = thread->nextTCB;
    thread->isAlive = false;
    thread->asleep = false;
    --NumberOfThreads;
    if (thread == CurrentlyRunningThread) G8RTOS_Yield();
    EndCriticalSection(state);
    return NO_ERROR;
}

sched_ErrCode_t G8RTOS_KillSelf(void)
{
    if (ExceptionNumber() != 0 || !launched) return INVALID_CONTEXT;
    return G8RTOS_KillThread(CurrentlyRunningThread->ThreadID);
}

sched_ErrCode_t G8RTOS_Add_APeriodicEvent(void (*handler)(void), uint8_t priority, int32_t IRQn)
{
    if (IRQn < 16 || IRQn >= 155) return IRQn_INVALID;
    if (priority > 6) return HWI_PRIORITY_INVALID;
    if (!handler) return INVALID_ARGUMENT;
    int32_t state = StartCriticalSection();
    IntDisable((uint32_t)IRQn);
    ramVectors[IRQn] = (uintptr_t)handler;
    __asm volatile("dsb\n isb" ::: "memory");
    IntPrioritySet((uint32_t)IRQn, priority << 5);
    IntPendClear((uint32_t)IRQn);
    IntEnable((uint32_t)IRQn);
    EndCriticalSection(state);
    return NO_ERROR;
}

sched_ErrCode_t G8RTOS_Add_PeriodicEvent(void (*handler)(void), uint32_t period, uint32_t execution)
{
    if (!handler || !period || period > INT32_MAX) return INVALID_ARGUMENT;
    int32_t state = StartCriticalSection();
    if (NumberOfPThreads == MAX_PTHREADS) {
        EndCriticalSection(state); return PERIODIC_LIMIT_REACHED;
    }
    ptcb_t *event = &pthreadControlBlocks[NumberOfPThreads];
    event->handler = handler;
    event->period = period;
    event->executeTime = execution;
    event->currentTime = SystemTime;
    if (!NumberOfPThreads) event->nextPTCB = event->previousPTCB = event;
    else {
        ptcb_t *head = &pthreadControlBlocks[0];
        event->nextPTCB = head;
        event->previousPTCB = head->previousPTCB;
        head->previousPTCB->nextPTCB = event;
        head->previousPTCB = event;
    }
    ++NumberOfPThreads;
    EndCriticalSection(state);
    return NO_ERROR;
}

void SysTick_Handler(void)
{
    ++SystemTime;
    for (uint32_t i = 0; i < MAX_THREADS; ++i) {
        tcb_t *thread = &threadControlBlocks[i];
        // Signed difference handles a deadline that crosses the 32-bit tick wrap.
        if (thread->isAlive && thread->asleep && (int32_t)(SystemTime - thread->sleepCount) >= 0)
            thread->asleep = false;
    }
    ptcb_t *event = &pthreadControlBlocks[0];
    for (uint32_t i = 0; i < NumberOfPThreads; ++i, event = event->nextPTCB) {
        event->currentTime = SystemTime;
        if ((int32_t)(SystemTime - event->executeTime) >= 0) {
            // Advance from the old deadline to keep the original phase.
            // Skip missed deadlines instead of running several callbacks in a burst.
            do { event->executeTime += event->period; }
            while ((int32_t)(SystemTime - event->executeTime) >= 0);
            event->handler();
        }
    }
    G8RTOS_Yield();
}
threadID_t G8RTOS_GetThreadID(void) { return CurrentlyRunningThread ? CurrentlyRunningThread->ThreadID : 0; }
uint32_t G8RTOS_GetNumberOfThreads(void) { return NumberOfThreads; }
