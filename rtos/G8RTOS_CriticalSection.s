/* TI Arm Clang / GNU unified assembly syntax (CCS 21). */
.syntax unified
.cpu cortex-m4
.thumb
.text
.p2align 2
.global StartCriticalSection
.type StartCriticalSection, %function
.thumb_func
StartCriticalSection:
    mrs r0, PRIMASK
    cpsid i
    bx lr
.size StartCriticalSection, .-StartCriticalSection

.global EndCriticalSection
.type EndCriticalSection, %function
.thumb_func
EndCriticalSection:
    dsb
    msr PRIMASK, r0
    isb
    bx lr
.size EndCriticalSection, .-EndCriticalSection
