#ifndef K1_PLATFORM_H
#define K1_PLATFORM_H
#include <stdint.h>
void plat_init(void);
void plat_puts(const char* s);
void plat_printf(const char* fmt, ...);
void plat_exit(void);
void k1_mark(uint32_t id);
void cyc_init(void);
uint32_t cyc_now(void);
void tick_init(void);
uint64_t tick_now(void);
#endif
