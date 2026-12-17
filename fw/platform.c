/* Console output and instruction-count markers.
 *  PLAT_NRF52840: legacy UART0 @0x40002000 (Renode model / real board).
 *  PLAT_QEMU:     ARM semihosting (qemu-system-arm -semihosting). */
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include "platform.h"

#if defined(PLAT_NRF52840)
/* UARTE0 (EasyDMA) @0x40002000: works on silicon and on Renode's
 * NRF52840_UART model, which nrf52840.repl instantiates with easyDMA: true. */
#define UARTE0     0x40002000u
#define REG(o)     (*(volatile uint32_t*)(UARTE0 + (o)))
#define STARTTX    0x008
#define ENDTX      0x120
#define ENABLE     0x500
#define PSELTXD    0x50C
#define BAUDRATE   0x524
#define TXD_PTR    0x544
#define TXD_MAXCNT 0x548
static volatile uint8_t txbyte;      /* EasyDMA source must be in RAM */

void plat_init(void)
{
    REG(PSELTXD)  = 6;            /* P0.06 = TX on nRF52840 DK (VCOM) */
    REG(BAUDRATE) = 0x01D60000;   /* 115200 (UARTE value) */
    REG(ENABLE)   = 8;            /* UARTE */
}
static void putc_(char c)
{
    txbyte = (uint8_t)c;
    REG(ENDTX) = 0;
    REG(TXD_PTR) = (uint32_t)&txbyte;
    REG(TXD_MAXCNT) = 1;
    REG(STARTTX) = 1;
    while (REG(ENDTX) == 0) { }
}
void plat_exit(void) { for (;;) { __asm volatile("wfi"); } }

#elif defined(PLAT_QEMU)
static int semi(int op, void* arg)
{
    register int r0 __asm("r0") = op;
    register void* r1 __asm("r1") = arg;
    __asm volatile("bkpt 0xAB" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}
void plat_init(void) { }
static void putc_(char c) { semi(0x03, &c); }
void plat_exit(void) { semi(0x18, (void*)0x20026); for (;;) { } }
#else
#error "define PLAT_NRF52840 or PLAT_QEMU"
#endif

void plat_puts(const char* s) { while (*s) { if (*s == '\n') putc_('\r'); putc_(*s++); } }

void plat_printf(const char* fmt, ...)
{
    char buf[192];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    plat_puts(buf);
}

/* The emulator sets a hook on this symbol and logs the executed-instruction
 * counter each time it is reached. Must stay out-of-line. */
volatile uint32_t k1_mark_id;
void __attribute__((noinline, used)) k1_mark(uint32_t id)
{
    k1_mark_id = id;
    __asm volatile("" ::: "memory");
}

/* DWT cycle counter: present on real Cortex-M4 silicon; emulators may
 * return 0, in which case the harness reports cycles as n/a. */
#define DEMCR      (*(volatile uint32_t*)0xE000EDFC)
#define DWT_CTRL   (*(volatile uint32_t*)0xE0001000)
#define DWT_CYCCNT (*(volatile uint32_t*)0xE0001004)
void cyc_init(void) { DEMCR |= (1u << 24); DWT_CYCCNT = 0; DWT_CTRL |= 1u; }
uint32_t cyc_now(void) { return DWT_CYCCNT; }

/* SysTick as a free-running 64-bit counter on the core clock. In an emulator
 * with deterministic instruction counting (qemu -icount shift=0) the core clock
 * advances exactly with executed instructions, so ticks give an instruction
 * count at SYSTICK_INSN_PER_TICK resolution. */
#define SYST_CSR (*(volatile uint32_t*)0xE000E010)
#define SYST_RVR (*(volatile uint32_t*)0xE000E014)
#define SYST_CVR (*(volatile uint32_t*)0xE000E018)
static volatile uint32_t systick_wraps;
#ifndef RESET_MODE
void SysTick_Handler(void) { systick_wraps++; }
#endif
void tick_init(void)
{
    SYST_RVR = 0x00FFFFFF; SYST_CVR = 0; SYST_CSR = 0x7;
    while (SYST_CVR == 0) { }      /* wait for the first reload before reading */
    systick_wraps = 0;
}
uint64_t tick_now(void)
{
    uint32_t w, v;
    do { w = systick_wraps; v = SYST_CVR; } while (w != systick_wraps);
    return ((uint64_t)w << 24) + (0x00FFFFFFu - v);
}
