/* Threads use MSP. Preserve EXC_RETURN and floating-point state per thread. */
.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb
.text
.p2align 2
.global G8RTOS_Start
.type G8RTOS_Start, %function
.thumb_func
G8RTOS_Start:
    cpsid i
    movs r0, #0
    msr CONTROL, r0
    isb
    ldr r0, =CurrentlyRunningThread
    ldr r0, [r0]
    ldr sp, [r0]
    add sp, sp, #8
    pop {r4-r11}
    pop {r0-r3, r12}
    ldr lr, [sp]        /* Return trap. */
    ldr r12, [sp, #4]   /* Hold entry address across any immediate interrupt. */
    add sp, sp, #12     /* Discard LR, PC, xPSR; stack is now aligned. */
    cpsie i
    bx r12             /* A void entry function has no incoming R12 value. */
.size G8RTOS_Start, .-G8RTOS_Start

.global PendSV_Handler
.type PendSV_Handler, %function
.thumb_func
PendSV_Handler:
    cpsid i
    tst lr, #0x10
    it eq
    vstmdbeq sp!, {s16-s31}
    push {r4-r11}
    push {r2, lr}
    ldr r0, =CurrentlyRunningThread
    ldr r1, [r0]
    str sp, [r1]
    bl G8RTOS_Scheduler
    ldr r0, =CurrentlyRunningThread
    ldr r1, [r0]
    ldr sp, [r1]
    pop {r2, lr}
    pop {r4-r11}
    tst lr, #0x10
    it eq
    vldmiaeq sp!, {s16-s31}
    cpsie i
    bx lr             /* Exception return restores the hardware frame. */
.size PendSV_Handler, .-PendSV_Handler
.ltorg
