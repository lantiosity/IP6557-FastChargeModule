#include "meter.h"
#include "board.h"
#include "i2c.h"

_Static_assert(INA_SHUNT_UOHM >= 2000 && INA_SHUNT_UOHM <= 100000, "Check shunt range");
_Static_assert(INA_SHUNT_UOHM % 25 == 0, "Use 25 micro-ohm increments");
_Static_assert(INA_SIGN == 1 || INA_SIGN == -1, "Bad current polarity");
_Static_assert(METER_OFF_BUS_COUNTS < METER_WAKE_BUS_COUNTS && METER_OFF_SHUNT_COUNTS < METER_WAKE_SHUNT_COUNTS,
               "Off thresholds must be below wake thresholds");

static int32_t rounded(int32_t numerator, int32_t divisor) {
    return (numerator + (numerator < 0 ? -divisor/2 : divisor/2)) / divisor;
}

// Exact input in milli-units, before rounding. INA ranges fit 0..9999.9.
void meter_format_reading(char out[7], int32_t numerator, uint32_t denominator) {
    uint32_t mag = numerator < 0 ? 0u : (uint32_t)numerator;
    uint32_t whole = mag / denominator, rem = mag % denominator;
    unsigned places = 4;
    uint32_t digits = whole * 10 + (rem * 10 + denominator/2) / denominator;
    // Re-round from the original fraction on a carry across a decade.
    while (digits >= 100000 && places > 1) {
        --places;
        digits = (mag + denominator/2) / denominator;
        denominator *= 10;
    }
    char *p = out + 6;
    *p = 0;
    for (unsigned i = 0; i < 5; ++i) {
        if (i == places) *--p = '.';
        *--p = (char)('0' + digits % 10);
        digits /= 10;
    }
}

static bool ina_word(uint8_t reg, uint16_t *v) {
    uint8_t buf[2];
    if (!i2c_reg_read(INA_ADDR, reg, buf)) return false;
    *v = ((uint16_t)buf[0] << 8) | buf[1];
    return true;
}

static unsigned median3(unsigned a, unsigned b, unsigned c) {
    if (a > b) { unsigned tmp = a; a = b; b = tmp; }
    return c < a ? a : (c > b ? b : c);
}

static unsigned push(MeterReading *r, unsigned raw, bool first) {
    unsigned mid = first ? raw : median3(r->prior, r->raw, raw);
    // Keep the last eight signs of raw movement, before the median hides
    // reversals. A plateau or a one-direction ramp can use the fast path.
    r->rising = first ? 0 : (r->rising << 1) | (raw > r->raw);
    r->falling = first ? 0 : (r->falling << 1) | (raw < r->raw);
    r->prior = first ? raw : r->raw;
    r->raw = raw;
    return mid;
}

// Refill on steps and zero crossings without discarding the median history.
static unsigned filter(MeterReading *r, unsigned mid, unsigned zero, unsigned step,
                       bool reset) {
    if (mid <= zero) mid = 0;
    unsigned target = mid * METER_FILTER_LENGTH;
    unsigned distance = target > r->sum ? target - r->sum : r->sum - target;
    if (reset || distance >= step * METER_FILTER_LENGTH || !mid || !r->shown) {
        if (reset || r->shown != mid || r->sum != target) {
            for (unsigned i = 0; i < METER_FILTER_LENGTH; ++i) r->window[i] = mid;
            r->sum = target;
            r->next = 0;
            r->shown = mid;
            r->quiet_q8 = (int32_t)(mid * 256);
        }
    } else {
        r->sum = r->sum - r->window[r->next] + mid;
        r->window[r->next] = mid;
        if (++r->next == METER_FILTER_LENGTH) r->next = 0;
        int32_t avg = (int32_t)(r->sum * 256 / METER_FILTER_LENGTH);
        int32_t d = avg - r->quiet_q8;
        if (distance >= 6 * METER_FILTER_LENGTH || !r->rising || !r->falling)
            r->quiet_q8 = avg;
        else if (d >= 640 || d <= -640)
            r->quiet_q8 += d / 2;
        else
            r->quiet_q8 += d / 24;
        int32_t change = r->quiet_q8 - (int32_t)r->shown * 256;
        if (change >= 192 || change <= -192)
            r->shown = (unsigned)(r->quiet_q8 + 128) / 256;
    }
    return r->shown;
}

void meter_sample(Meter *m) {
    uint16_t id, raw_v, raw_s;
    // A new reading is published only after all four transfers succeed.
    if (!ina_word(0xFE, &id) || id != 0x5449 ||
        !ina_word(0xFF, &id) || (id & 0xFFF0) != 0x2260 ||
        !ina_word(0x02, &raw_v) || !ina_word(0x01, &raw_s)) {
        m->status = METER_OFFLINE;
        return;
    }
    if (raw_v > 28800 || raw_s == 0x8000 || raw_s == 0x7FFF) {
        m->status = METER_INVALID;
        return;
    }
    int32_t shunt = (int16_t)raw_s * INA_SIGN;
    if (shunt < 0) shunt = 0;
    bool first = m->status != METER_VALID;
    unsigned v = push(&m->bus, raw_v, first);
    unsigned a = push(&m->shunt, shunt, first);
    bool was_off = !first && m->output_off;
    m->output_off = was_off ? v < METER_WAKE_BUS_COUNTS && a < METER_WAKE_SHUNT_COUNTS
                            : v <= METER_OFF_BUS_COUNTS && a <= METER_OFF_SHUNT_COUNTS;
    // Integrate before the slower display smoothing, without rounding to mW.
    m->energy_power = !m->output_off && a * 2500u >= ENERGY_MIN_MA * INA_SHUNT_UOHM &&
                      v * a >= ENERGY_MIN_MW * (INA_SHUNT_UOHM * 8u / 25u) ? v * a : 0;
    bool reset = first || was_off != m->output_off;
    raw_v = filter(&m->bus, m->output_off ? 0 : v, METER_ZERO_BUS_COUNTS, METER_STEP_BUS_COUNTS, reset);
    shunt = filter(&m->shunt, m->output_off ? 0 : a, METER_ZERO_SHUNT_COUNTS, METER_STEP_SHUNT_COUNTS, reset);
    m->mv = rounded(raw_v * 5, 4);               // 1.25 mV per count
    m->ma = rounded(shunt * 2500, INA_SHUNT_UOHM);   // 2.5 uV per count
    // Multiply the original codes, preserving sub-mA precision.
    m->mw = rounded(raw_v * shunt, INA_SHUNT_UOHM * 8 / 25);
    meter_format_reading(m->text[0], raw_v * 5, 4);
    meter_format_reading(m->text[1], shunt * 2500, INA_SHUNT_UOHM);
    meter_format_reading(m->text[2], raw_v * shunt, INA_SHUNT_UOHM * 8 / 25);
    m->status = METER_VALID;
}
