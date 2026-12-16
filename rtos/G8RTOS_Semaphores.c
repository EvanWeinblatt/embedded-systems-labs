#include "../G8RTOS_Semaphores.h"
#include "../G8RTOS_CriticalSection.h"
#include "../G8RTOS_Scheduler.h"

void G8RTOS_InitSemaphore(semaphore_t *s, int32_t value)
{
    int32_t state = StartCriticalSection();
    *s = value;
    EndCriticalSection(state);
}
void G8RTOS_WaitSemaphore(semaphore_t *s)
{
    int32_t state = StartCriticalSection();
    // A negative result means the caller must wait for a permit.
    if (--*s < 0) {
        CurrentlyRunningThread->blocked = s;
        G8RTOS_Yield();
    }
    EndCriticalSection(state);
}
void G8RTOS_SignalSemaphore(semaphore_t *s)
{
    int32_t state = StartCriticalSection();
    // Zero or negative after signaling means at least one thread was waiting.
    if (++*s <= 0 && CurrentlyRunningThread) {
        tcb_t *thread = CurrentlyRunningThread->nextTCB;
        while (!thread->isAlive) thread = thread->nextTCB;
        tcb_t *start = thread;
        do {
            if (thread->isAlive && thread->blocked == s) {
                // Release one waiter. It resumes after its original Wait call.
                thread->blocked = 0;
                G8RTOS_Yield();
                break;
            }
            thread = thread->nextTCB;
        } while (thread != start);
    }
    EndCriticalSection(state);
}
