#include "platform.h"
#include "i2c.h"

// Single-master open drain. External pull-ups set high levels.
void i2c_init(void) {
    platform_gpio(INA_SCL, 6, true);
    platform_gpio(INA_SDA, 6, true);
    platform_delay_us(10);
}

static bool clock_high(void) {
    platform_set(INA_SCL, true);
    uint32_t t = platform_ticks_ms();
    while (!platform_level(INA_SCL)) {
        if (platform_ticks_ms() - t >= 2) return false;
    }
    platform_delay_us(5);
    return true;
}

static bool start(void) {
    platform_set(INA_SDA, true);
    platform_delay_us(5);
    if (!clock_high() || !platform_level(INA_SDA)) return false;
    platform_set(INA_SDA, false);
    platform_delay_us(5);
    platform_set(INA_SCL, false);
    return true;
}

static bool stop(void) {
    platform_set(INA_SCL, false);
    platform_set(INA_SDA, false);
    platform_delay_us(5);
    bool ok = clock_high();
    platform_set(INA_SDA, true);
    platform_delay_us(5);
    return ok && platform_level(INA_SDA);
}

static bool pulse(bool release, bool *sample) {
    platform_set(INA_SDA, release);
    platform_delay_us(5);
    if (!clock_high()) return false;
    if (sample) *sample = platform_level(INA_SDA);
    platform_set(INA_SCL, false);
    return true;
}

static bool send(uint8_t value) {
    for (unsigned mask = 128; mask; mask >>= 1) {
        if (!pulse((value & mask) != 0, 0)) return false;
    }
    bool nack;
    return pulse(true, &nack) && !nack;
}

bool i2c_reg_read(uint8_t addr, uint8_t reg, uint8_t data[2]) {
    if (!start()) return false;
    bool ok = send(addr << 1) && send(reg) &&
              start() && send((addr << 1) | 1);
    for (unsigned n = 0; ok && n < 2; ++n) {
        uint8_t v = 0;
        for (unsigned i = 0; i < 8; ++i) {
            bool bit;
            if (!pulse(true, &bit)) { ok = false; break; }
            v = (v << 1) | bit;
        }
        if (ok) ok = pulse(n == 1, 0); // ACK MSB, NACK LSB
        data[n] = v;
    }
    return stop() && ok;
}
