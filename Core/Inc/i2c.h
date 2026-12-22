#pragma once
#include <stdbool.h>
#include <stdint.h>

void i2c_init(void);
bool i2c_reg_read(uint8_t addr, uint8_t reg, uint8_t data[2]);
