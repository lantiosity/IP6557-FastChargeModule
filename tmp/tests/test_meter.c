#include "board.h"
#include "energy.h"
#include "i2c.h"
#include "lcd.h"
#include "meter.h"
#include "ui.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint16_t bus = 9876, shunt = 4937, die = 0x2261;
static bool connected = true;
static uint8_t frame[LCD_HEIGHT][LCD_WIDTH * 2];
static unsigned reads, lines;

bool i2c_reg_read(uint8_t addr, uint8_t reg, uint8_t data[2]) {
    assert(addr == 0x40);
    ++reads;
    if (!connected) return false;
    uint16_t word;
    switch (reg) {
        case 0xFE: word = 0x5449; break;
        case 0xFF: word = die; break;
        case 0x02: word = bus; break;
        case 0x01: word = shunt; break;
        default: assert(0); return false;
    }
    data[0] = word >> 8;
    data[1] = word;
    return true;
}

static unsigned left, ypos, width, bottom;
static bool dma_error, lit;
static const uint8_t *pending;
static uint8_t old_line[LCD_WIDTH*2];
void lcd_window(unsigned x, unsigned y, unsigned w, unsigned h) {
    assert(!pending && x+w <= LCD_WIDTH && y+h <= LCD_HEIGHT);
    left = x; ypos = y; width = w; bottom = y+h;
}
static void finish_line(void) {
    if (pending) {
        assert(!memcmp(pending, old_line, width*2)); // DMA has not released this buffer
        memcpy(frame[ypos++]+2*left,pending,width*2);
        pending = NULL;
    }
}
void lcd_line(const uint8_t *pixels, unsigned bytes) {
    finish_line();
    assert(ypos < bottom && bytes == 2*width);
    memcpy(old_line,pixels,bytes);
    pending = pixels;
    ++lines;
}
bool lcd_end(void) {
    finish_line();
    assert(ypos == bottom);
    return !dma_error;
}
void lcd_enable_backlight(void) { lit = true; }

// Check the rendered foreground against the measured 180-degree panel window.
static void check_row_layout(void) {
    assert(LCD_X0 == 0 && LCD_Y0 == 16 && LCD_WIDTH == 160 && LCD_HEIGHT == 96);
    for (unsigned y = 0; y < LCD_HEIGHT; ++y) {
        bool tab = false, value = false;
        for (unsigned x = 0; x < LCD_WIDTH; ++x) {
            unsigned c = frame[y][2*x] * 256u + frame[y][2*x+1];
            if (c == 0x0042 || c == 0x1125) continue; // background and rules
            if (x < 24) tab = true;
            else if (x < 126) value = true;
            assert(y % 24 >= 2 && y % 24 < 22);
        }
        bool occupied = y % 24 >= 2 && y % 24 < 22;
        assert(tab == occupied && value == occupied);
    }
}

static void preview(const Meter *m, const char *name, unsigned expected) {
    lines = 0;
    assert(ui_display(m) && lit && lines == expected);
    if (m->status == METER_VALID) check_row_layout();
    FILE *f = fopen(name, "wb");
    assert(f);
    fprintf(f, "P6\n%d %d\n255\n", LCD_WIDTH, LCD_HEIGHT);
    for (int y = 0; y < LCD_HEIGHT; ++y) {
        for (int x = 0; x < LCD_WIDTH * 2; x += 2) {
            unsigned c = frame[y][x] * 256u + frame[y][x+1];
            fputc((c >> 11) * 255 / 31, f);
            fputc(((c >> 5) & 63) * 255 / 63, f);
            fputc((c & 31) * 255 / 31, f);
        }
    }
    assert(fclose(f) == 0);
}

static void number_test(int32_t num, uint32_t den, const char *expected) {
    char s[7];
    meter_format_reading(s,num,den);
    assert(!strcmp(s,expected));
}

static void test_filter(void) {
    Meter m = {0};
    for (unsigned i = 0; i < 180; ++i) {
        bus = 1 + i % 4;
        shunt = (uint16_t)((int)(i % 5) - 2);
        meter_sample(&m);
        assert(m.status == METER_VALID && !m.mv && !m.ma && !m.mw);
    }
    bus = 4000; shunt = 2000;
    meter_sample(&m);
    assert(!m.mv && !m.ma);
    meter_sample(&m);
    assert(m.mv == 5000 && m.ma == 1000 && m.mw == 5000);
    // A single high spike and a single dropout must not move the display.
    bus = 16000; shunt = 8000; meter_sample(&m);
    assert(m.mv == 5000 && m.mw == 5000);
    bus = 4000; shunt = 2000; meter_sample(&m); meter_sample(&m);
    bus = shunt = 0; meter_sample(&m);
    assert(m.mv == 5000 && m.mw == 5000);
    bus = 4000; shunt = 2000; meter_sample(&m); meter_sample(&m);
    unsigned changes = 0;
    for (unsigned i = 0; i < 600; ++i) {
        uint16_t v = m.bus.shown, a = m.shunt.shown;
        bus = 3998 + (i*3 % 5);
        shunt = 1997 + (i*5 % 7);
        meter_sample(&m);
        changes += (v != m.bus.shown || a != m.shunt.shown);
        assert(m.mw == (m.bus.shown * m.shunt.shown + 800) / 1600);
    }
    assert(changes == 0);
    printf("PASS: loaded ripple, %u changes / 600 frames\n", changes);
    bus = 4001; shunt = 2001;
    for (int i = 0; i < 90; ++i) meter_sample(&m);
    assert(m.bus.shown == bus && m.shunt.shown == shunt);
    bus = shunt = 0;
    meter_sample(&m); meter_sample(&m);
    assert(!m.mv && !m.ma && !m.mw);
    bus = 4000; shunt = METER_ZERO_SHUNT_COUNTS+1;
    for (int i = 0; i < 90; ++i) meter_sample(&m);
    assert(m.bus.shown == bus && m.shunt.shown == shunt);
    connected = false; meter_sample(&m);
    assert(m.status == METER_OFFLINE);
    connected = true; bus = 16000; shunt = 5000;
    meter_sample(&m);
    assert(m.status == METER_VALID && m.mv == 20000 && m.ma == 2500 && m.mw == 50000);
    shunt = 0x7fff; meter_sample(&m);
    assert(m.status == METER_INVALID);
    shunt = (uint16_t)-45; bus = 4000; meter_sample(&m);
    assert(m.status == METER_VALID && !m.ma && m.mv == 5000);
}

static void test_shutdown(void) {
    Meter m = {0};
    bus = 4000; shunt = 2000;
    meter_sample(&m);
    // Simulate the last part of a capacitor discharge and a small offset.
    bus = METER_OFF_BUS_COUNTS; shunt = METER_OFF_SHUNT_COUNTS;
    meter_sample(&m);
    assert(!m.output_off && m.mv == 5000);
    meter_sample(&m);
    assert(m.output_off && !m.bus.sum && !m.shunt.sum);
    assert(!strcmp(m.text[0],"0.0000") && !strcmp(m.text[1],"0.0000")
           && !strcmp(m.text[2],"0.0000"));
    bus = METER_WAKE_BUS_COUNTS-1; shunt = METER_WAKE_SHUNT_COUNTS-1;
    for (int i = 0; i < 60; ++i) {
        meter_sample(&m);
        assert(m.output_off && !m.mv && !m.ma && !m.mw);
    }
    bus = 4000; shunt = 0;
    meter_sample(&m); meter_sample(&m);
    assert(!m.output_off && m.mv == 5000 && !m.ma && !m.mw);
    bus = 2; shunt = 80;
    meter_sample(&m); meter_sample(&m);
    assert(!m.output_off && !m.mv && m.ma == 40);
    bus = shunt = 0; meter_sample(&m); meter_sample(&m);
    assert(m.output_off);
    shunt = METER_WAKE_SHUNT_COUNTS; meter_sample(&m); meter_sample(&m);
    assert(!m.output_off && m.shunt.shown == shunt);
}

static void test_slow_ramp(void) {
    Meter m = {0};
    for (unsigned i = 0; i <= 120; ++i) {
        bus = 4000+i; shunt = 2000-i;
        meter_sample(&m);
        if (i >= METER_FILTER_LENGTH+1) {
            assert(m.bus.shown == bus - 4);
            assert(m.shunt.shown == shunt + 4);
        }
    }
    for (int i = 0; i < METER_FILTER_LENGTH+1; ++i) meter_sample(&m);
    assert(m.bus.shown == bus && m.shunt.shown == shunt);
}

static void test_energy(void) {
    Meter m = {0};
    uint32_t now = UINT32_MAX - 500;
    bus = 4000; shunt = 2000; // 5 V, 1 A
    meter_sample(&m); energy_update(&m, now);
    assert(!strcmp(m.energy.text, "0.0000") && !m.energy.wh);
    // 5 W for 720 s = exactly 1 Wh. Include counter rollover and variable dt.
    for (unsigned i = 0; i < 43200; ++i) {
        now += i % 3 == 0 ? 16 : 17;
        energy_update(&m, now);
        if (i == 43198) assert(!m.energy.wh && !strcmp(m.energy.text, "999.98"));
    }
    assert(m.energy.mwh == 1000 && !m.energy.remainder_uj);
    assert(m.energy.wh && !strcmp(m.energy.text, "1.0000"));
    assert(m.energy.seconds == 720 && m.energy.sub_ms == 0);
    assert(!strcmp(m.energy.duration, "00:12:00"));
    // Stop, hold the last measurement and resume exactly at the cutoff.
    m.output_off = true;
    energy_update(&m, now);
    for (unsigned n = 0; n < ENERGY_RESET_MS/20; ++n) energy_update(&m, now += 20);
    assert(!m.energy.pending && m.energy.mwh == 1000);
    assert(m.energy.seconds == 720 && !m.energy.sub_ms);
    m.output_off = false;
    energy_update(&m, now);
    assert(m.energy.mwh == 1000);
    m.output_off = true;
    energy_update(&m, now);
    for (unsigned n = 0; n < ENERGY_RESET_MS/20; ++n) energy_update(&m, now += 20);
    assert(!m.energy.pending);
    energy_update(&m, ++now); // first millisecond beyond the cutoff
    assert(m.energy.pending && m.energy.mwh == 1000 && m.energy.wh);
    assert(m.energy.seconds == 720 && !m.energy.sub_ms);
    m.output_off = false;
    energy_update(&m, ++now);
    assert(!m.energy.pending && !m.energy.mwh && !m.energy.remainder_uj && !m.energy.wh);
    assert(!m.energy.seconds && !m.energy.sub_ms && !m.energy.show_time);
    energy_update(&m, now += 20);
    assert(m.energy.remainder_uj == 100000);
    m.status = METER_OFFLINE;
    energy_update(&m, now += 20);
    m.status = METER_VALID;
    energy_update(&m, now += ENERGY_RESET_MS + 1000);
    assert(m.energy.remainder_uj == 100000);
    energy_update(&m, now += 200);
    assert(m.energy.remainder_uj == 100000);
    assert(m.energy.sub_ms == 20 && !m.energy.seconds);
    // Tiny current, low power, and reverse current do not accumulate.
    m = (Meter){0};
    bus = 16000; shunt = 9;
    meter_sample(&m); energy_update(&m, now);
    assert(!m.energy_power && !m.output_off);
    bus = 800; shunt = 12;
    meter_sample(&m); meter_sample(&m); energy_update(&m, now += 20);
    assert(!m.energy_power);
    bus = 4000; shunt = (uint16_t)-100;
    meter_sample(&m); meter_sample(&m); energy_update(&m, now += 20);
    assert(!m.energy_power && !m.energy.remainder_uj);
    assert(!m.energy.seconds && !m.energy.sub_ms);
    // 5.00125 V * 5 mA = 25.00625 mW for 160 ms gives 4001 uJ.
    bus = 4001; shunt = 10;
    meter_sample(&m); meter_sample(&m); energy_update(&m, now += 20);
    for (int i = 0; i < 8; ++i) energy_update(&m, now += 20);
    assert(m.energy.remainder_uj == 4001 && !m.energy.fraction);
    assert(m.energy.sub_ms == 160);
    m.energy.mwh = 999; m.energy.remainder_uj = 3599999;
    energy_update(&m, now);
    assert(!strcmp(m.energy.text,"999.99") && !m.energy.wh);
    m.energy.mwh = 12345678;
    energy_update(&m, now);
    assert(!strcmp(m.energy.text,"12346") && m.energy.wh);
    puts("PASS: energy, units, small loads, time wrap, exact cutoff, restart, missing samples");
}

static void test_duration(void) {
    Meter m = {.status=METER_VALID};
    uint32_t now = UINT32_MAX - 1000;
    energy_update(&m, now);
    assert(!m.energy.show_time && !strcmp(m.energy.duration,"00:00:00"));
    energy_update(&m, now += SUMMARY_PAGE_MS-1);
    assert(!m.energy.show_time);
    energy_update(&m, ++now);
    assert(m.energy.show_time);
    energy_update(&m, now += SUMMARY_PAGE_MS);
    assert(!m.energy.show_time);
    m.energy.seconds = 3599;
    m.energy.sub_ms = 990;
    m.energy_power = 8000000;
    energy_update(&m, now);
    assert(!strcmp(m.energy.duration,"00:59:59"));
    energy_update(&m, now += 17);
    assert(!strcmp(m.energy.duration,"01:00:00") && m.energy.sub_ms == 7);
    m.energy.seconds = 360000;
    energy_update(&m, now);
    assert(!strcmp(m.energy.duration,"100:00:00"));
    m.energy.seconds = 3600000;
    energy_update(&m, now);
    assert(!strcmp(m.energy.duration,"999:59:59"));
    m.energy.seconds = 15;
    m.energy.sub_ms = 410;
    m.output_off = true;
    energy_update(&m,now);
    for (unsigned i=0; i<100; ++i) energy_update(&m, now += 20);
    assert(m.energy.seconds == 15 && m.energy.sub_ms == 410);
    m.output_off = false;
    energy_update(&m, now += 20);
    energy_update(&m, now += 20);
    assert(m.energy.seconds == 15 && m.energy.sub_ms == 430);
    puts("PASS: page timing, hours, sub-second pause/resume, timer rollover");
}

int main(void) {
    number_test(-1234,10,"0.0000");
    number_test(1234,10,"0.1234");
    number_test(12345,10,"1.2345");
    number_test(12345,1,"12.345");
    number_test(123455,1,"123.46");
    number_test(999994,100,"9.9999");
    number_test(999995,100,"10.000");
    number_test(999995,10,"100.00");
    number_test(999949,1,"999.95");
    number_test(999995,1,"1000.0");
    Meter m = {0};
    meter_sample(&m);
    assert(reads == 4 && m.status == METER_VALID);
    assert(m.mv == 12345 && m.ma == 2469 && m.mw == 30474);
    assert(!strcmp(m.text[0],"12.345") && !strcmp(m.text[1],"2.4685"));
    m.energy.mwh = 386; m.energy.remainder_uj = 1512000;
    energy_update(&m,0);
    preview(&m, "tmp/build/preview.ppm", LCD_HEIGHT);
    m.energy.mwh = 12456;
    energy_update(&m,0);
    preview(&m, "tmp/build/wh.ppm", 84);
    uint8_t original[sizeof frame];
    memcpy(original,frame,sizeof frame);
    m.energy.seconds = 3723;
    energy_update(&m,SUMMARY_PAGE_MS);
    assert(m.energy.show_time && !strcmp(m.energy.duration,"01:02:03"));
    preview(&m, "tmp/build/duration.ppm", 84);
    assert(!memcmp(original,frame,3*sizeof frame/4));
    m.energy.seconds = 360000;
    energy_update(&m,SUMMARY_PAGE_MS);
    preview(&m, "tmp/build/long.ppm", 80);
    energy_update(&m,2*SUMMARY_PAGE_MS);
    lines = 0;
    assert(ui_display(&m) && lines == 84 && !memcmp(frame,original,sizeof frame));
    shunt = (uint16_t)-205;
    meter_sample(&m);
    assert(m.ma == 2469); // reject a one-frame impulse
    meter_sample(&m);
    assert(!m.ma && !m.mw && !strcmp(m.text[1],"0.0000") && !strcmp(m.text[2],"0.0000"));
    bus = 1; shunt = 1;
    meter_sample(&m);
    meter_sample(&m);
    assert(!strcmp(m.text[0],"0.0000") && !strcmp(m.text[1],"0.0000"));
    assert(ui_display(&m));
    shunt = 0x8000;
    meter_sample(&m);
    assert(m.status == METER_INVALID);
    connected = false;
    meter_sample(&m);
    assert(m.status == METER_OFFLINE);
    preview(&m, "tmp/build/offline.ppm", LCD_HEIGHT);
    connected = true;
    die = 0x2270;
    meter_sample(&m);
    assert(m.status == METER_OFFLINE);
    die = 0x2260;
    bus = 28800;
    shunt = 32766;
    meter_sample(&m);
    assert(m.status == METER_VALID && m.mv == 36000 && m.ma == 16383 && m.mw == 589788);
    assert(!strcmp(m.text[2],"589.79"));
    preview(&m, "tmp/build/limits.ppm", LCD_HEIGHT);
    bus = 28801;
    meter_sample(&m);
    assert(m.status == METER_INVALID);
    bus = shunt = 0;
    meter_sample(&m);
    assert(m.status == METER_VALID && !m.mw && !m.ma && !m.mv);
    m.energy = (EnergyState){0};
    energy_update(&m,0);
    preview(&m, "tmp/build/zero.ppm", 84);
    lines = 0;
    assert(ui_display(&m) && lines == 80);
    uint8_t saved[sizeof frame];
    memcpy(saved,frame,sizeof frame);
    dma_error = true;
    assert(!ui_display(&m));
    dma_error = false;
    lines = 0;
    assert(ui_display(&m) && lines == LCD_HEIGHT && !memcmp(frame,saved,sizeof frame));
    test_filter();
    test_shutdown();
    test_slow_ramp();
    test_energy();
    test_duration();
    puts("PASS: only 0x40, INA226 ID, five digits, zero clamp, limits, recovery, DMA ownership, partial repaint");
    return 0;
}
