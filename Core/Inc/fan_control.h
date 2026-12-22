#pragma once
#include <stdint.h>

typedef struct {
    uint32_t adc, filtered, ohms, demand_pct;
    uint32_t start_ms, fault;
} FanState;

void fan_control(FanState *f, uint32_t adc, uint32_t now);
