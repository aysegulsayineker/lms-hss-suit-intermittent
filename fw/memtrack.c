/* Heap and stack measurement.
 * Heap: wolfCrypt allocations are routed through wolfSSL_SetAllocators to a
 *       counting wrapper around newlib malloc; current and peak bytes are
 *       tracked (requested sizes, not allocator overhead).
 * Stack: the region [_sstack,_estack) is painted with 0xC5C5C5C5 at reset.
 *       Before each measured call the unused part below SP is repainted;
 *       afterwards the lowest overwritten word gives the peak depth. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include "memtrack.h"

extern uint32_t _sstack, _estack, _sheap, _eheap;
#define STACK_PAINT 0xC5C5C5C5u

static size_t heap_cur, heap_peak;
static unsigned heap_calls;

typedef struct { size_t sz; size_t pad; } hdr_t;   /* keeps 8-byte alignment */

void* mt_malloc(size_t sz)
{
    hdr_t* h = (hdr_t*)malloc(sz + sizeof(hdr_t));
    if (!h) return NULL;
    h->sz = sz;
    heap_cur += sz; heap_calls++;
    if (heap_cur > heap_peak) heap_peak = heap_cur;
    return h + 1;
}
void mt_free(void* p)
{
    hdr_t* h;
    if (!p) return;
    h = (hdr_t*)p - 1;
    heap_cur -= h->sz;
    free(h);
}
void* mt_realloc(void* p, size_t sz)
{
    void* n = mt_malloc(sz);
    if (n && p) {
        size_t old = ((hdr_t*)p - 1)->sz;
        memcpy(n, p, old < sz ? old : sz);
        mt_free(p);
    }
    return n;
}

void   heap_reset(void) { heap_peak = heap_cur; heap_calls = 0; }
size_t heap_peak_bytes(void) { return heap_peak; }
size_t heap_cur_bytes(void) { return heap_cur; }
unsigned heap_alloc_calls(void) { return heap_calls; }

/* newlib sbrk over the linker heap region */
void* _sbrk(ptrdiff_t inc)
{
    static uint8_t* brk = 0;
    uint8_t* prev;
    if (!brk) brk = (uint8_t*)&_sheap;
    if (brk + inc > (uint8_t*)&_eheap) { errno = ENOMEM; return (void*)-1; }
    prev = brk; brk += inc;
    return prev;
}

void __attribute__((noinline)) stack_repaint(void)
{
    uint32_t sp;
    uint32_t* p;
    __asm volatile("mov %0, sp" : "=r"(sp));
    for (p = &_sstack; (uint32_t)p < sp - 64; p++) *p = STACK_PAINT;
}

uint32_t stack_sp(void)
{
    uint32_t sp;
    __asm volatile("mov %0, sp" : "=r"(sp));
    return sp;
}

/* Address of the lowest stack word that is no longer paint. */
uint32_t stack_low_water(void)
{
    uint32_t* p = &_sstack;
    while (p < &_estack && *p == STACK_PAINT) p++;
    return (uint32_t)p;
}

uint32_t stack_region_bytes(void) { return (uint32_t)&_estack - (uint32_t)&_sstack; }
