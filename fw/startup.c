/* Minimal Cortex-M4 startup: copy .data, zero .bss, paint the stack, run main. */
#include <stdint.h>

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _sstack, _estack;
extern int main(void);

#define STACK_PAINT 0xC5C5C5C5u

void Reset_Handler(void) __attribute__((naked, noreturn));
void Default_Handler(void) { for (;;) { } }

/* Fault handlers print nothing; a hang is visible as a missing result line. */
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void);

__attribute__((section(".isr_vector"), used))
const void* const vectors[16] = {
    &_estack, Reset_Handler, Default_Handler, HardFault_Handler,
    Default_Handler, Default_Handler, Default_Handler, 0, 0, 0, 0,
    Default_Handler, Default_Handler, 0, Default_Handler, SysTick_Handler,
};

static void __attribute__((noreturn, used)) reset_c(void)
{
    uint32_t *src = &_sidata, *dst;
    for (dst = &_sdata; dst < &_edata;) *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss;) *dst++ = 0;
    /* Enable FPU (CP10/CP11) in case the toolchain emits FP instructions. */
    *(volatile uint32_t*)0xE000ED88 |= (0xFu << 20);
    main();
    for (;;) { }
}

void Reset_Handler(void)
{
    /* Paint the whole stack region before any C code uses it. */
    __asm volatile(
        "ldr r0, =_sstack\n"
        "ldr r1, =_estack\n"
        "ldr r2, =0xC5C5C5C5\n"
        "1: cmp r0, r1\n"
        "   bhs 2f\n"
        "   str r2, [r0], #4\n"
        "   b 1b\n"
        "2: ldr r0, =_estack\n"
        "   mov sp, r0\n"
        "   b reset_c\n");
}
