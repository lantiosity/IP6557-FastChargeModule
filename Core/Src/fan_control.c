#include "fan_control.h"
#include "board.h"

_Static_assert(32 < FAN_OFF_ADC && FAN_OFF_ADC < FAN_ON_ADC &&
               FAN_ON_ADC < FAN_FULL_ADC && FAN_FULL_ADC < 4063, "fan thresholds");
_Static_assert(FAN_MIN_PCT >= 5 && FAN_MIN_PCT <= 100 && FAN_MIN_PCT % 5 == 0,
               "50 Hz PWM has 5 percent resolution");

void fan_control(FanState *f, uint32_t adc, uint32_t now) {
    f->adc = adc;
    f->fault = adc <= 32 || adc >= 4063;
    if (f->fault) { // including ADC timeout, an open NTC or a short
        f->ohms = f->filtered = 0;
        f->demand_pct = 100;
        f->start_ms = now;
        return;
    }
    f->ohms = ((4095u - adc) * 10000u + adc/2) / adc;
    // Average in time, but never delay a hot reading at the full-speed limit.
    uint32_t v = (!f->filtered || adc >= FAN_FULL_ADC) ? adc :
                 (f->filtered + adc + 1) / 2;
    f->filtered = v;
    if (v <= FAN_OFF_ADC || (!f->demand_pct && v < FAN_ON_ADC)) {
        f->demand_pct = 0;
        return;
    }
    if (!f->demand_pct) f->start_ms = now;
    if (now - f->start_ms < FAN_KICK_MS || v >= FAN_FULL_ADC) {
        f->demand_pct = 100;
        return;
    }
    uint32_t span = FAN_FULL_ADC - FAN_ON_ADC;
    uint32_t rise = v > FAN_ON_ADC ? v - FAN_ON_ADC : 0;
    uint32_t steps = (100 - FAN_MIN_PCT) / 5;
    f->demand_pct = FAN_MIN_PCT + 5 * ((rise * steps + span/2) / span);
}
