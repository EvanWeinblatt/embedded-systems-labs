#include <stdbool.h>
#include "threads.h"
#include "MultimodDrivers/multimod.h"
#include "MultimodDrivers/multimod_mic.h"
#include "MultimodDrivers/multimod_dac.h"
#include "driverlib/sysctl.h"
#include "driverlib/fpu.h"
#include "driverlib/timer.h"
#include "driverlib/interrupt.h"
volatile int32_t lab6Status;
static void Check(int32_t status)
{ if (status && !lab6Status) lab6Status = status; }
int main(void)
{
    SysCtlClockSet(SYSCTL_SYSDIV_2_5 | SYSCTL_USE_PLL |
                  SYSCTL_OSC_MAIN | SYSCTL_XTAL_16MHZ);
    FPUEnable();
    FPULazyStackingEnable();
    G8RTOS_Init();
    IntMasterDisable();
    UART_Init();
    G8RTOS_InitSemaphore(&sem_SPIA, 1);
    G8RTOS_InitSemaphore(&sem_I2CA, 1);
    G8RTOS_InitSemaphore(&sem_PCA9555_Debounce, 0);
    for (uint32_t i = 0; i < 4; ++i) Check(G8RTOS_InitFIFO(i));
    SysCtlDelay(SysCtlClockGet()/300); // Let the panel power settle for 10 ms.
    ST7789_Init();
    JOYSTICK_Init();
    MultimodMic_Init();
    MultimodButtons_Init();
    MultimodDAC_Init();
    Check(G8RTOS_AddThread(Idle_Thread, 255, "idle"));
    Check(G8RTOS_AddThread(Mic_Thread, 10, "mic"));
    Check(G8RTOS_AddThread(Speaker_Thread, 15, "speaker"));
    Check(G8RTOS_AddThread(Read_Buttons, 20, "buttons"));
    Check(G8RTOS_AddThread(Volume_Thread, 25, "volume"));
    Check(G8RTOS_AddThread(Display_Thread, 40, "display"));
    Check(G8RTOS_Add_APeriodicEvent(Mic_Handler, 2, MIC_INTERRUPT));
    Check(G8RTOS_Add_APeriodicEvent(DAC_Timer_Handler, 1, DAC_INTERRUPT));
    Check(G8RTOS_Add_APeriodicEvent(Button_Handler, 3, INT_GPIOE));
    Check(G8RTOS_Add_PeriodicEvent(Update_Volume, 20, 1));
    G8RTOS_SignalSemaphore(&sem_PCA9555_Debounce);
    UARTprintf("\nLab 6: left=1kHz, right=2kHz input level\n");
    UARTprintf("SW1=1k SW2=2k SW3=3k SW4=stop SW1+SW2=mic loopback\n");
    if (!lab6Status) {
        // Equal periods from the same clock prevent long-term loopback drift.
        TimerEnable(TIMER0_BASE, TIMER_A);
        TimerEnable(TIMER1_BASE, TIMER_A);
        lab6Status = G8RTOS_Launch();
    }
    UARTprintf("Startup failed: %d\n", lab6Status);
    while (1) { }
}
