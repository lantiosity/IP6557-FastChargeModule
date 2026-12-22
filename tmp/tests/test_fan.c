#include "platform.h"
#include "fan.h"
#include "fan_control.h"
#include <assert.h>
#include <stdio.h>

// Run the real ISR with simulated pin writes, without memory-mapped I/O.
#undef FAN_ENABLE
#define FAN_ENABLE 1
static bool output;
static void mock_set(unsigned pin, bool high) {
    assert(pin == FAN_POS);
    output = high;
}
#define platform_set mock_set
#include "../../Core/Src/fan.c"
void platform_gpio(unsigned pin, unsigned mode, bool high) { (void)pin; (void)mode; (void)high; assert(0); }
void platform_delay_us(uint32_t us) { (void)us; assert(0); }
uint32_t platform_ticks_ms(void) { assert(0); return 0; }

static void pwm_period(unsigned percent, uint32_t time, unsigned expected) {
    duty_ticks = percent / 5;
    unsigned count = 0;
    for (unsigned n = 0; n < 20; ++n) {
        fan_tick(time + n);
        count += output;
    }
    assert(5 * count == expected && fan_output_pct == expected);
}

int main(void) {
    FanState f = {0};
    fan_control(&f, 2196, 0);
    assert(!f.demand_pct && f.ohms > 8640 && f.ohms < 8660);
    fan_control(&f, 3450, 250);
    assert(f.demand_pct == 100 && f.ohms == 1870);
    fan_control(&f, 3032, 2000);
    assert(f.demand_pct == 100);
    for (unsigned i = 0; i < 8; ++i) fan_control(&f, 2258, 3000 + 250*i);
    assert(!f.demand_pct);
    for (unsigned i = 0; i < 10; ++i) fan_control(&f, 2400, 6000 + 250*i);
    assert(!f.demand_pct);
    f = (FanState){0};
    uint32_t start = UINT32_MAX - 400;
    fan_control(&f, FAN_ON_ADC, start);
    assert(f.demand_pct == 100);
    fan_control(&f, FAN_ON_ADC, start + FAN_KICK_MS - 1);
    assert(f.demand_pct == 100);
    fan_control(&f, FAN_ON_ADC, start + FAN_KICK_MS);
    assert(f.demand_pct == FAN_MIN_PCT);
    fan_control(&f, 2400, 500);
    assert(f.demand_pct == FAN_MIN_PCT);
    for (unsigned i = 0; i < 10; ++i) fan_control(&f, 2750, 1000 + i*250);
    assert(f.demand_pct == 80);
    for (unsigned i = 0; i < 4096; ++i) {
        f = (FanState){0};
        fan_control(&f, i, 0);
        fan_control(&f, i, 1500);
        assert(f.demand_pct <= 100 && f.demand_pct % 5 == 0);
        if (i <= 32 || i >= 4063) assert(f.fault && f.demand_pct == 100);
        else if (i < FAN_ON_ADC) assert(!f.fault && !f.demand_pct);
        else if (i >= FAN_FULL_ADC) assert(f.demand_pct == 100);
        else assert(f.demand_pct >= FAN_MIN_PCT);
    }
    fan_control(&f, 2200, 2000);
    assert(!f.fault && !f.demand_pct);
    armed = true;
    for (unsigned pct = 0; pct <= 100; pct += 5) pwm_period(pct, pct * 4, pct);
    pwm_period(0, 1100, 100);
    last_ms = 1200;
    pwm_period(0, 1200, 0);
    puts("PASS: NTC, thermal replay, start, wrap, hysteresis, fault, 4096 codes, PWM and stale data");
    return 0;
}
