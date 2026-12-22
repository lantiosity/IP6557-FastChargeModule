#pragma once
#include <stdint.h>

void fan_init(void);
void fan_update(void);
void fan_tick(uint32_t now);
