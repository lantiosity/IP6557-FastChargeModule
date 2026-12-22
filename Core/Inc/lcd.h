#pragma once
#include <stdbool.h>
#include <stdint.h>

void lcd_init(void);
void lcd_raw_window(unsigned x, unsigned y, unsigned w, unsigned h);
void lcd_window(unsigned x, unsigned y, unsigned w, unsigned h);
void lcd_line(const uint8_t *pixels, unsigned bytes);
bool lcd_end(void);
void lcd_enable_backlight(void);
