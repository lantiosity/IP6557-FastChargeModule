#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board.h"

typedef struct {
    volatile uint32_t cfg[2], idr, odr, bsrr;
} PlatformPort;

static inline PlatformPort *platform_port(unsigned pin) {
    return (PlatformPort *)(uintptr_t)(0x40010800u + (pin >> 4) * 1024u);
}
static inline void platform_set(unsigned pin, bool high) {
    platform_port(pin)->bsrr = 1u << ((pin & 15u) + (high ? 0 : 16));
}
static inline bool platform_level(unsigned pin) {
    return (platform_port(pin)->idr >> (pin & 15u)) & 1u;
}

void platform_gpio(unsigned pin, unsigned mode, bool high);
extern uint32_t platform_core_mhz;
void platform_init(void);
void platform_delay_us(uint32_t us);
uint32_t platform_ticks_ms(void);
