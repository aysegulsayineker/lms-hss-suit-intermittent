#ifndef K1_MEMTRACK_H
#define K1_MEMTRACK_H
#include <stddef.h>
#include <stdint.h>
void* mt_malloc(size_t sz);
void  mt_free(void* p);
void* mt_realloc(void* p, size_t sz);
void   heap_reset(void);
size_t heap_peak_bytes(void);
size_t heap_cur_bytes(void);
unsigned heap_alloc_calls(void);
void     stack_repaint(void);
uint32_t stack_sp(void);
uint32_t stack_low_water(void);
uint32_t stack_region_bytes(void);
#endif
