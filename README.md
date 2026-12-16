# Cortex-M4 RTOS and audio labs

Selected Microprocessor Applications II source for the TI TM4C123 LaunchPad and MultiMod board.

**Original project dates.** Fall 2026 coursework. The real-time audio source snapshot is dated November 17, 2026.

- [RTOS implementation excerpts](rtos) contain priority scheduling, PendSV context switching, blocking semaphores, and FIFO messaging in C and ARM assembly.
- [Real-time audio application](audio) samples a microphone at 10 kHz, computes input tone levels with Goertzel filters, and uses a timer-driven DAC to generate tones or play back the microphone signal.

The examples depend on the course G8RTOS interfaces and MultiMod drivers, TI TivaWare, and TM4C123 board startup and linker files. Use the original lab workspace and TI Arm Clang to build for hardware.
