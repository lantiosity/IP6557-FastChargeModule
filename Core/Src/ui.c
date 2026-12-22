#include "ui.h"
#include "board.h"
#include "lcd.h"
#include "digits.h"

_Static_assert(LCD_WIDTH == 160 && LCD_HEIGHT >= 96, "Landscape layout");
enum { LEFT = 24, RIGHT = 126, HEIGHT = 20, ROW_HEIGHT = LCD_HEIGHT / 4 };
enum Page { LIVE, MWH, WH, TIME };
_Static_assert(LCD_HEIGHT % 4 == 0 && ROW_HEIGHT >= HEIGHT + 4, "Equal rows");
static uint8_t lines[2][LCD_WIDTH * 2];
static uint8_t *line;
static unsigned slot;
static void begin_line(void) { line = lines[slot ^= 1]; }

// Each row of a 5x7 glyph is encoded in the low five bits.
static const uint8_t glyph[][7] = {
    ['0']={14,17,17,17,17,17,14}, ['1']={4,12,4,4,4,4,14},
    ['2']={14,17,1,2,4,8,31}, ['3']={30,1,1,14,1,1,30},
    ['4']={2,6,10,18,31,2,2}, ['5']={31,16,16,30,1,1,30},
    ['6']={6,8,16,30,17,17,14}, ['7']={31,1,2,4,8,8,8},
    ['8']={14,17,17,14,17,17,14}, ['9']={14,17,17,15,1,2,12},
    ['A']={14,17,17,31,17,17,17}, ['B']={30,17,17,30,17,17,30},
    ['C']={15,16,16,16,16,16,15}, ['D']={30,17,17,17,17,17,30},
    ['E']={31,16,16,30,16,16,31}, ['F']={31,16,16,30,16,16,16},
    ['G']={15,16,16,23,17,17,15}, ['I']={14,4,4,4,4,4,14},
    ['L']={16,16,16,16,16,16,31}, ['N']={17,25,25,21,19,19,17},
    ['O']={14,17,17,17,17,17,14}, ['P']={30,17,17,30,16,16,16},
    ['R']={30,17,17,30,20,18,17}, ['T']={31,4,4,4,4,4,4},
    ['U']={17,17,17,17,17,17,14}, ['V']={17,17,17,17,17,10,4},
    ['W']={17,17,17,21,21,21,10}
};

static void pixel(unsigned x, uint16_t c) {
    if (x >= LCD_WIDTH) return;
    line[2*x] = c >> 8;
    line[2*x+1] = c;
}

// The error screen replaces all values, so old readings cannot look live.
static void message(int y, int top, const char *s, uint16_t color) {
    int dy = y - top;
    if (dy < 0 || dy >= 14) return;
    int x = LCD_WIDTH / 2 + 1;
    for (const char *p = s; *p; ++p) x -= 6;
    for (; *s; ++s, x += 12) {
        unsigned bits = glyph[(unsigned char)*s][dy/2];
        for (int i = 0; i < 5; ++i) {
            if (bits & (16u >> i)) {
                pixel(x+2*i, color);
                pixel(x+2*i+1, color);
            }
        }
    }
}

// Repaint the entire field so a moving decimal never leaves a trace.
static void symbol(unsigned x, const uint8_t *row, unsigned bytes, const uint16_t ink[16]) {
    for (unsigned i = 0; i < bytes; ++i) {
        pixel(x++, ink[row[i] >> 4]);
        pixel(x++, ink[row[i] & 15]);
    }
}

static void draw_value(const char *s, unsigned dy, const uint16_t ink[16]) {
    unsigned x = 26;
    for (; *s; ++s) {
        if (*s == '.') {
            if (dy >= 16) {
                static const uint8_t dot[4][4] = {
                    {4,14,14,4},{14,15,15,14},{14,15,15,14},{4,14,14,4}
                };
                for (int i = 0; i < 4; ++i) pixel(x+i, ink[dot[dy-16][i]]);
            }
            x += 7;
        } else {
            symbol(x, digits[*s-'0'][dy], 8, ink);
            x += 19;
        }
    }
}

static void draw_duration(const char *s, unsigned dy, const uint16_t ink[16]) {
    bool wide = s[2] != ':';
    unsigned x = 26;
    for (; *s; ++s) {
        if (*s == ':') {
            if ((dy >= 4 && dy < 8) || (dy >= 12 && dy < 16)) {
                unsigned edge = (dy & 3) == 0 || (dy & 3) == 3 ? 5 : 15;
                pixel(x, ink[edge]);
                pixel(x+1, ink[15]);
                pixel(x+2, ink[15]);
                pixel(x+3, ink[edge]);
            }
            x += wide ? 6 : 9;
        } else {
            symbol(x, digits[*s-'0'][dy], 8, ink);
            x += wide ? 17 : 19;
        }
    }
}

static uint16_t blend(unsigned a, unsigned b, unsigned n) {
    unsigned m = 15 - n;
    return ((((a >> 11)*m + (b >> 11)*n)/15) << 11) |
           (((((a >> 5)&63)*m + ((b >> 5)&63)*n)/15) << 5) |
           (((a&31)*m + (b&31)*n)/15);
}

static bool draw_row(unsigned row, const char *s, bool full, enum Page page) {
    static const uint16_t color[] = {0x45DF, 0x3F75, 0xFDC7, 0xC45F, 0xFBF2};
    unsigned label = page == TIME ? 4 : row;
    const uint16_t bg = 0x0042, c = color[label];
    uint16_t ink[16], tab[16], unit[16];
    for (unsigned i = 0; i < 16; ++i) {
        ink[i] = blend(bg, blend(c,0xffff,3), i);
        if (full) {
            tab[i] = blend(c,bg,i);
            unit[i] = blend(bg,c,i);
        }
    }
    unsigned top = row*ROW_HEIGHT, end = top + ROW_HEIGHT;
    unsigned first = top + (ROW_HEIGHT - HEIGHT)/2;
    unsigned x0 = full ? 0 : LEFT, x1 = full ? LCD_WIDTH : (page == TIME ? 158 : RIGHT);
    unsigned y0 = full ? top : first, y1 = full ? end : first+HEIGHT;
    lcd_window(x0, y0, x1-x0, y1-y0);
    for (unsigned y = y0; y < y1; ++y) {
        begin_line();
        for (unsigned x = x0; x < x1; ++x)
            pixel(x, row && y == top && x >= 3 && x < 157 ? 0x1125 : bg);
        unsigned dy = y - first;
        if (dy < HEIGHT) {
            if (page == TIME) draw_duration(s, dy, ink);
            else draw_value(s, dy, ink);
            if (full) {
                // Rounded color tab with a dark, optically centred letter.
                unsigned edge = dy < 10 ? dy : 19-dy;
                unsigned cut = edge == 0 ? 3 : edge == 1 ? 1 : 0;
                for (unsigned x = 2+cut; x < 22-cut; ++x) pixel(x, c);
                if (edge >= 2) symbol(4,digits[13+label][dy],8,tab);
                if (row < 3) {
                    symbol(135,digits[10+row][dy],8,unit);
                } else if (page != TIME && dy >= 4 && dy < 18) {
                    bool wh = page == WH;
                    for (unsigned j = wh ? 1 : 0; j < 3; ++j)
                        symbol(128+10*j-(wh ? 5 : 0),units[j][dy-4],5,unit);
                }
            }
        }
        lcd_line(line+2*x0, (x1-x0)*2);
    }
    return lcd_end();
}

bool ui_display(const Meter *m) {
    static int previous = -1;
    static enum Page last_page;
    bool full = previous != (int)m->status;
    previous = -1; // repair all static content on the next frame after a DMA error
    if (m->status == METER_VALID) {
        for (unsigned row = 0; row < 3; ++row)
            if (!draw_row(row,m->text[row],full,LIVE)) return false;
        enum Page page = m->energy.show_time ? TIME : (m->energy.wh ? WH : MWH);
        const char *s = page == TIME ? m->energy.duration : m->energy.text;
        if (!draw_row(3,s,full || page != last_page,page)) return false;
        last_page = page;
    } else if (full) {
        lcd_window(0,0,LCD_WIDTH,LCD_HEIGHT);
        for (int y = 0; y < LCD_HEIGHT; ++y) {
            begin_line();
            for (unsigned x = 0; x < LCD_WIDTH; ++x) pixel(x, 0x0042);
            message(y, LCD_HEIGHT/2-20, "INA226", 0xFFFF);
            message(y, LCD_HEIGHT/2+6, m->status == METER_INVALID ? "RANGE" : "OFFLINE", 0xFB88);
            lcd_line(line,LCD_WIDTH*2);
        }
        if (!lcd_end()) return false;
    }
    previous = m->status;
    if (full) lcd_enable_backlight();
    return true;
}
