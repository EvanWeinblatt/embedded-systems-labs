#include "threads.h"
#include "goertzel.h"
#include "MultimodDrivers/multimod.h"
#include "MultimodDrivers/multimod_dac.h"
#include "driverlib/adc.h"
#include "driverlib/timer.h"
#include "G8RTOS/G8RTOS_CriticalSection.h"
semaphore_t sem_PCA9555_Debounce, sem_SPIA, sem_I2CA;
volatile uint32_t current_volume = 512, output_hz, loopback, micSamples;
volatile uint32_t micDrops, dacSamples, detected1, detected2;
AudioRing loopFIFO;
static int16_t window[AUDIO_N];
static uint32_t cursor;

int16_t Goertzel_ReadSample(int index)
{
    (void)index;
    // Both detectors replay this same window; neither consumes the other's data.
    return cursor < AUDIO_N ? window[cursor++] : 0;
}
void Idle_Thread(void) { while (1) { __asm volatile("wfi"); } }
void Mic_Thread(void)
{
    while (1) {
        int32_t mean = 0;
        for (uint32_t i = 0; i < AUDIO_N; ++i) {
            window[i] = (int16_t)G8RTOS_ReadFIFO(MIC_FIFO);
            mean += window[i];
        }
        // Remove the remaining DC offset before measuring either tone.
        mean /= AUDIO_N;
        for (uint32_t i = 0; i < AUDIO_N; ++i) window[i] -= mean;
        cursor = 0;
        uint32_t a = goertzel(DETECT_1, AUDIO_FS, AUDIO_N, Goertzel_ReadSample, 0);
        cursor = 0;
        uint32_t b = goertzel(DETECT_2, AUDIO_FS, AUDIO_N, Goertzel_ReadSample, 0);
        detected1 = a;
        detected2 = b;
        if (a > 65535) a = 65535;
        if (b > 65535) b = 65535;
        G8RTOS_WriteFIFO(DISPLAY_FIFO, (a << 16) | b);
    }
}
void Speaker_Thread(void)
{
    while (1) {
        uint32_t buttons = G8RTOS_ReadFIFO(BUTTONS_FIFO);
        int32_t state = StartCriticalSection();
        // Stop wins if switches are pressed together. SW1+SW2 selects loopback.
        if (buttons & SW4) { output_hz = 0; loopback = 0; }
        else if ((buttons & (SW1 | SW2)) == (SW1 | SW2)) {
            loopFIFO.head = loopFIFO.tail = loopFIFO.count = 0;
            output_hz = 0;
            loopback = 1;
        } else if (buttons & SW1) { output_hz = 1000; loopback = 0; }
        else if (buttons & SW2) { output_hz = 2000; loopback = 0; }
        else if (buttons & SW3) { output_hz = 3000; loopback = 0; }
        EndCriticalSection(state);
    }
}
void Volume_Thread(void)
{
    while (1) {
        uint32_t xy = G8RTOS_ReadFIFO(JOYSTICK_FIFO);
        // Absolute stick position: bottom is quiet, top is full scale.
        uint32_t target = Audio_Volume(xy);
        current_volume = (3*current_volume + target)/4;
    }
}
static void Bar(uint16_t x, uint16_t old, uint16_t height, uint16_t color)
{
    // Only redraw the changed part of each bar so display traffic stays small.
    if (height > old) ST7789_DrawRectangle(x, 240-height, 50, height-old, color);
    else if (old > height) ST7789_DrawRectangle(x, 240-old, 50, old-height, ST7789_BLACK);
}
void Display_Thread(void)
{
    uint16_t old1 = 0, old2 = 0;
    while (1) {
        uint32_t packed = G8RTOS_ReadFIFO(DISPLAY_FIFO);
        uint32_t a = packed >> 16, b = packed & 65535;
        // A 500-count peak tone fills the 200-pixel plot; stronger tones saturate.
        uint16_t h1 = a > 500 ? 200 : a*200/500;
        uint16_t h2 = b > 500 ? 200 : b*200/500;
        G8RTOS_WaitSemaphore(&sem_SPIA);
        Bar(35, old1, h1, ST7789_GREEN);
        Bar(155, old2, h2, ST7789_BLUE);
        ST7789_DrawHLine(25, 241, 190, ST7789_RED);
        G8RTOS_SignalSemaphore(&sem_SPIA);
        old1 = h1; old2 = h2;
        sleep(20);
    }
}
void Read_Buttons(void)
{
    uint8_t previous = 0;
    while (1) {
        G8RTOS_WaitSemaphore(&sem_PCA9555_Debounce);
        sleep(20);
        // Poll through release while INT is masked; a held switch fires once.
        do {
            G8RTOS_WaitSemaphore(&sem_I2CA);
            uint8_t buttons = MultimodButtons_Get();
            G8RTOS_SignalSemaphore(&sem_I2CA);
            if (buttons && buttons != previous) G8RTOS_WriteFIFO(BUTTONS_FIFO, buttons);
            previous = buttons;
            sleep(20);
        } while (previous || !GPIOPinRead(BUTTONS_INT_GPIO_BASE, BUTTONS_INT_PIN));
        GPIOIntClear(BUTTONS_INT_GPIO_BASE, BUTTONS_INT_PIN);
        GPIOIntEnable(BUTTONS_INT_GPIO_BASE, BUTTONS_INT_PIN);
        // Catch a press that arrived between the final read and re-enabling INT.
        if (!GPIOPinRead(BUTTONS_INT_GPIO_BASE, BUTTONS_INT_PIN)) Button_Handler();
    }
}
void Update_Volume(void)
{
    // SS2 belongs to the joystick. SS1 remains dedicated to the microphone.
    G8RTOS_WriteFIFO(JOYSTICK_FIFO, JOYSTICK_GetXY());
}
void Mic_Handler(void)
{
    uint32_t data[4];
    ADCIntClear(ADC0_BASE, 1);
    uint32_t count = ADCSequenceDataGet(ADC0_BASE, 1, data);
    static int32_t biasQ8 = 1526*256;
    for (uint32_t i = 0; i < count; ++i) {
        int32_t raw = data[i] & 4095;
        // Track the mic's DC bias instead of assuming it sits at half supply.
        biasQ8 += (raw*256 - biasQ8)/1024;
        int16_t centered = (int16_t)(raw - biasQ8/256);
        ++micSamples;
        if (G8RTOS_WriteFIFO(MIC_FIFO, (uint32_t)(int32_t)centered)) ++micDrops;
        if (loopback) {
            int32_t state = StartCriticalSection();
            AudioRing_Push(&loopFIFO, centered);
            EndCriticalSection(state);
        }
    }
}
void Button_Handler(void)
{
    GPIOIntDisable(BUTTONS_INT_GPIO_BASE, BUTTONS_INT_PIN);
    GPIOIntClear(BUTTONS_INT_GPIO_BASE, BUTTONS_INT_PIN);
    G8RTOS_SignalSemaphore(&sem_PCA9555_Debounce);
}
void DAC_Timer_Handler(void)
{
    static uint32_t phase, lastHz, step, wasEnabled, primed;
    TimerIntClear(TIMER1_BASE, TIMER_TIMA_TIMEOUT);
    ++dacSamples;
    uint32_t hz = output_hz, stream = loopback;
    uint32_t enabled = hz || stream;
    if (enabled != wasEnabled) {
        MultimodDAC_Enable(enabled);
        wasEnabled = enabled;
    }
    if (!enabled) { primed = 0; phase = 0; return; }
    int16_t sample = 0;
    if (stream) {
        int32_t state = StartCriticalSection();
        // A small lead keeps ADC/DAC interrupt timing from starving the output.
        if (!primed && loopFIFO.count >= 8) primed = 1;
        if (primed) {
            sample = AudioRing_Pop(&loopFIFO);
            if (!loopFIFO.count) primed = 0;
        }
        EndCriticalSection(state);
    } else {
        primed = 0;
        if (hz != lastHz) { step = Audio_PhaseStep(hz); lastHz = hz; }
        sample = Audio_Sine(phase);
        phase += step;
    }
    uint16_t value = Audio_Scale(sample, current_volume);
    // The board exposes two outputs; keep left and right at the same level.
    MultimodDAC_Write(0, value);
    MultimodDAC_Write(1, value);
}
