#include "platform.h"
#include "meter.h"
#include "fan.h"
#include "energy.h"
#include "i2c.h"
#include "lcd.h"
#include "ui.h"
#ifdef LCD_RULER
#include "test_ruler.h"
#endif

// Available in the SWD watch window, even if the LCD flex differs.
Meter meter;

// Completed frames and elapsed microseconds, readable over SWD.
volatile struct {
    uint32_t frames, missed, errors, sample_us, draw_us, peak_us, last_ms;
} stats;

#define CYCLES (*(volatile uint32_t *)0xe0001004u)
_Static_assert(DISPLAY_FPS > 0 && DISPLAY_FPS <= 1000, "invalid frame rate");

int main(void) {
    platform_init();
    fan_init();
    lcd_init();
    i2c_init();
#ifdef LCD_RULER
    show_ruler();
#endif
    uint32_t next = platform_ticks_ms(), fraction = 0, fan_due = next;
    for (;;) {
        while ((int32_t)(platform_ticks_ms() - next) < 0) __asm volatile ("wfi");
        uint32_t now = platform_ticks_ms(), start = CYCLES;
        if ((int32_t)(now - fan_due) >= 0) {
            fan_update();
            fan_due = now + FAN_PERIOD_MS;
        }
        uint32_t before = CYCLES;
        meter_sample(&meter);
        energy_update(&meter, platform_ticks_ms());
        uint32_t middle = CYCLES;
        bool ok = ui_display(&meter);
        uint32_t end = CYCLES;
        stats.sample_us = (middle - before) / platform_core_mhz;
        stats.draw_us = (end - middle) / platform_core_mhz;
        uint32_t duration = (end - start) / platform_core_mhz;
        if (ok) ++stats.frames;
        else ++stats.errors;
        if (stats.frames > 1 && duration > stats.peak_us) stats.peak_us = duration;
        stats.last_ms = platform_ticks_ms();
        // 16,17,17 ms at 60 Hz, without cumulative rounding drift.
        fraction += 1000;
        next += fraction / DISPLAY_FPS;
        fraction %= DISPLAY_FPS;
        if ((int32_t)(stats.last_ms - next) > 0) {
            ++stats.missed;
            next = stats.last_ms;
        }
    }
}
