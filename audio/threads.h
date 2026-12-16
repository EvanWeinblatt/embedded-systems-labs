#ifndef THREADS_H
#define THREADS_H
#include "G8RTOS/G8RTOS.h"
#include "audio.h"
#define BUTTONS_FIFO 0
#define JOYSTICK_FIFO 1
#define MIC_FIFO 2
#define DISPLAY_FIFO 3
extern semaphore_t sem_PCA9555_Debounce, sem_SPIA, sem_I2CA;
extern volatile uint32_t current_volume, output_hz, loopback, micSamples;
extern volatile uint32_t micDrops, dacSamples, detected1, detected2;
extern AudioRing loopFIFO;
int16_t Goertzel_ReadSample(int index);
void Idle_Thread(void);
void Mic_Thread(void);
void Speaker_Thread(void);
void Volume_Thread(void);
void Display_Thread(void);
void Read_Buttons(void);
void Update_Volume(void);
void Mic_Handler(void);
void Button_Handler(void);
void DAC_Timer_Handler(void);
#endif
