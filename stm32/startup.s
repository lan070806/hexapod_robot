.syntax unified
.cpu cortex-m4
.fpu fpv4-sp-d16
.thumb

.section .isr_vector, "a", %progbits
.global g_pfnVectors
.type g_pfnVectors, %object
g_pfnVectors:
    .word _estack
    .word Reset_Handler
    /* 向量 15 对应 SysTick，供按键和串口计时。 */
    .rept 13
    .word Default_Handler
    .endr
    .word SysTick_Handler
    .rept 37
    .word Default_Handler
    .endr
    .word USART1_IRQHandler
    .rept 14
    .word Default_Handler
    .endr
    .word UART4_IRQHandler
    .rept 14
    .word Default_Handler
    .endr
    .word OTG_FS_IRQHandler
    .rept 14
    .word Default_Handler
    .endr
.size g_pfnVectors, .-g_pfnVectors

.section .text.Reset_Handler, "ax", %progbits
.global Reset_Handler
.type Reset_Handler, %function
.thumb_func
Reset_Handler:
    /* 初始化 C 数据区，随后进入主程序。 */
    ldr r0, =_sidata
    ldr r1, =_sdata
    ldr r2, =_edata
1:
    cmp r1, r2
    bcs 2f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 1b
2:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0
3:
    cmp r1, r2
    bcs 4f
    str r3, [r1], #4
    b 3b
4:
    ldr r0, =_siramfunc
    ldr r1, =_sramfunc
    ldr r2, =_eramfunc
7:
    cmp r1, r2
    bcs 8f
    ldr r3, [r0], #4
    str r3, [r1], #4
    b 7b
8:
    bl main
5:
    b 5b
.size Reset_Handler, .-Reset_Handler

.section .text.Default_Handler, "ax", %progbits
.global Default_Handler
.type Default_Handler, %function
.thumb_func
Default_Handler:
6:
    b 6b
.size Default_Handler, .-Default_Handler
