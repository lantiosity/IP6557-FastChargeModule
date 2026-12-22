#include "meter.h"
#include "i2c.h"
#include <stdio.h>
#include <assert.h>

// Feed one bus/shunt sample per frame to the same implementation as the MCU.
static unsigned v, s;
bool i2c_reg_read(uint8_t addr, uint8_t reg, uint8_t data[2]) {
    assert(addr == 0x40);
    unsigned word = reg == 0xfe ? 0x5449 : reg == 0xff ? 0x2261 : reg == 2 ? v : s;
    data[0] = word >> 8;
    data[1] = word;
    return true;
}

int main(void) {
    Meter m = {0};
    while (scanf("%u %u", &v, &s) == 2) {
        meter_sample(&m);
        assert(m.status == METER_VALID);
        printf("%u %u %s %s %s\n", m.bus.shown, m.shunt.shown,
               m.text[0], m.text[1], m.text[2]);
    }
    return 0;
}
