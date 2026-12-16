#include "../G8RTOS_IPC.h"
#include "../G8RTOS_CriticalSection.h"

static G8RTOS_FIFO_t FIFOs[MAX_NUMBER_OF_FIFOS];

static uint32_t *Advance(G8RTOS_FIFO_t *fifo, uint32_t *pointer)
{
    ++pointer;
    // Wrap back to the start instead of stepping outside the buffer.
    return pointer == fifo->buffer + FIFO_SIZE ? fifo->buffer : pointer;
}

int32_t G8RTOS_InitFIFO(uint32_t FIFO_index)
{
    int32_t state;
    G8RTOS_FIFO_t *fifo;
    if (FIFO_index >= MAX_NUMBER_OF_FIFOS) return FIFO_ERROR;
    state = StartCriticalSection();
    fifo = &FIFOs[FIFO_index];
    fifo->head = fifo->tail = fifo->buffer;
    fifo->lostData = fifo->count = 0;
    G8RTOS_InitSemaphore(&fifo->currentSize, 0);
    G8RTOS_InitSemaphore(&fifo->mutex, 1);
    fifo->initialized = true;
    EndCriticalSection(state);
    return FIFO_OK;
}

int32_t G8RTOS_ReadFIFO(uint32_t FIFO_index)
{
    uint32_t data;
    int32_t state;
    G8RTOS_FIFO_t *fifo;
    if (FIFO_index >= MAX_NUMBER_OF_FIFOS || !FIFOs[FIFO_index].initialized)
        return FIFO_ERROR;
    fifo = &FIFOs[FIFO_index];
    // Wait for data before taking the reader lock.
    G8RTOS_WaitSemaphore(&fifo->currentSize);
    G8RTOS_WaitSemaphore(&fifo->mutex);
    state = StartCriticalSection();
    data = *fifo->head;
    fifo->head = Advance(fifo, fifo->head);
    --fifo->count;
    G8RTOS_SignalSemaphore(&fifo->mutex);
    EndCriticalSection(state);
    return (int32_t)data;
}

int32_t G8RTOS_WriteFIFO(uint32_t FIFO_index, uint32_t data)
{
    int32_t state, result = FIFO_OK;
    G8RTOS_FIFO_t *fifo;
    if (FIFO_index >= MAX_NUMBER_OF_FIFOS || !FIFOs[FIFO_index].initialized)
        return FIFO_ERROR;
    state = StartCriticalSection();
    fifo = &FIFOs[FIFO_index];
    if (fifo->count == FIFO_SIZE) {
        // Full: discard the oldest value and keep the newest one.
        fifo->head = Advance(fifo, fifo->head);
        ++fifo->lostData;
        result = FIFO_ERROR;
    } else {
        ++fifo->count;
    }
    // Writers use a short critical section rather than waiting on the reader lock.
    *fifo->tail = data;
    fifo->tail = Advance(fifo, fifo->tail);
    // Overwriting replaces an existing item; it must not create another permit.
    if (result == FIFO_OK) G8RTOS_SignalSemaphore(&fifo->currentSize);
    EndCriticalSection(state);
    return result;
}
