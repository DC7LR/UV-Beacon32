/* uv32-keytest startup. ARMv6-M only. Interrupts stay masked throughout. */
    .syntax unified
    .cpu cortex-m0
    .thumb

    .section .vectors, "a", %progbits
    .globl vectors
vectors:
    .word _estack
    .word Reset_Handler
    .word Hang                 /* NMI */
    .word Hang                 /* HardFault */

    .text
    .thumb_func
    .globl Reset_Handler
Reset_Handler:
    cpsid i
    ldr r0, =_estack
    mov sp, r0
    ldr r0, =_sbss             /* clear the few variables */
    ldr r1, =_ebss
    movs r2, #0
1:  cmp r0, r1
    bhs 2f
    stm r0!, {r2}
    b 1b
2:  bl main_c
    .thumb_func
Hang:
    b Hang
    .ltorg
