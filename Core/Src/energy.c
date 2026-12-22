#include "energy.h"
#include "board.h"

// One mW * one ms is one microjoule. Split before multiplying so no
// 64-bit division runtime is needed on the Cortex-M3.
enum { POWER_DIV = INA_SHUNT_UOHM * 8 / 25, UJ_PER_MWH = 3600000 };
_Static_assert(ENERGY_MAX_GAP_MS <= 1000, "Interval too long for 32-bit integration");
_Static_assert(SUMMARY_PAGE_MS > ENERGY_MAX_GAP_MS, "Summary page too short");

static void integrate(EnergyState *e, uint32_t dt) {
    uint32_t p = e->previous_power;
    if (!p) return; // duration uses the same minimum load as energy
    e->sub_ms += dt;
    if (e->sub_ms >= 1000) {
        e->sub_ms -= 1000;
        if (e->seconds < UINT32_MAX) ++e->seconds;
    }
    uint32_t frac = (p % POWER_DIV) * dt + e->fraction;
    uint32_t uj = e->remainder_uj + (p / POWER_DIV) * dt + frac / POWER_DIV;
    e->fraction = frac % POWER_DIV;
    e->remainder_uj = uj % UJ_PER_MWH;
    uint32_t whole = uj / UJ_PER_MWH;
    e->mwh = whole > UINT32_MAX - e->mwh ? UINT32_MAX : e->mwh + whole;
}

static void two_digits(char *out, unsigned value) {
    out[0] = '0' + value / 10;
    out[1] = '0' + value % 10;
}

static void duration_text(EnergyState *e) {
    unsigned t = e->seconds > 3599999u ? 3599999u : e->seconds;
    unsigned hours = t / 3600;
    char *p = e->duration;
    if (hours >= 100) *p++ = '0' + hours / 100;
    two_digits(p, hours % 100);
    p[2] = ':';
    two_digits(p + 3, t / 60 % 60);
    p[5] = ':';
    two_digits(p + 6, t % 60);
    p[8] = 0;
}

static void energy_text(EnergyState *e) {
    e->wh = e->mwh >= 1000;
    if (!e->wh) {
        // Use 0.1 uWh increments. Do not round 999.999 mWh to 1000.0.
        uint32_t value = e->mwh * 10000 + e->remainder_uj / 360;
        if (value > 9999900) value = 9999900;
        meter_format_reading(e->text, value, 10);
    } else if (e->mwh < 9999950) {
        meter_format_reading(e->text, e->mwh * 10 + e->remainder_uj / 360000, 10);
    } else {
        // The five-digit field can show up to 99999 whole Wh.
        uint32_t whole = e->mwh >= 99999000 ? 99999 : (e->mwh + 500) / 1000;
        e->text[5] = 0;
        for (unsigned i = 5; i; --i) {
            e->text[i-1] = '0' + whole % 10;
            whole /= 10;
        }
    }
}

void energy_update(Meter *m, uint32_t now) {
    EnergyState *e = &m->energy;
    if (m->status != METER_VALID) {
        e->valid = false; // loss of I2C is not evidence of shutdown
        return;
    }
    uint32_t dt = now - e->last_ms;
    bool continuous = e->valid && dt <= ENERGY_MAX_GAP_MS;
    // Page changes follow wall time, including pauses in charging.
    if (!e->valid) {
        e->show_time = false;
        e->page_start = now;
    } else if (now - e->page_start >= SUMMARY_PAGE_MS) {
        uint32_t pages = (now - e->page_start) / SUMMARY_PAGE_MS;
        if (pages & 1u) e->show_time = !e->show_time;
        e->page_start += pages * SUMMARY_PAGE_MS;
    }
    if (continuous) {
        if (!e->off) integrate(e, dt);
        if (e->off && now - e->off_since > ENERGY_RESET_MS) e->pending = true;
    }
    if (m->output_off) {
        if (!continuous || !e->off) e->off_since = now;
    } else if (e->pending) {
        e->mwh = e->remainder_uj = e->fraction = 0;
        e->seconds = e->sub_ms = 0;
        e->page_start = now;
        e->show_time = false;
        e->pending = false;
    }
    e->previous_power = m->output_off ? 0 : m->energy_power;
    e->last_ms = now;
    e->off = m->output_off;
    e->valid = true;
    energy_text(e);
    duration_text(e);
}
