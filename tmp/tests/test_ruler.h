// Test-only firmware. Paint all 162 x 132 addresses, including outside the
// guessed visible area. The thin white frame encloses x=0..159, y=16..111.
static void show_ruler(void) {
    static const uint8_t numerals[10][5] = {
        {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
        {7,4,7,1,7},{7,4,7,5,7},{7,1,1,1,1},{7,5,7,5,7},{7,5,7,1,7}
    };
    static uint8_t pixels[2][324];
    lcd_raw_window(0,0,162,132);
    for (unsigned y=0; y<132; ++y) {
        uint8_t *p = pixels[y & 1];
        unsigned k = y%8, label = y-k;
        for (unsigned x=0; x<162; ++x) {
            uint16_t c = (y/8)&1 ? 0x020c : 0x08c6;
            if (x>=160 || y<16 || y>111) c = 0xf800;
            if (x==0 || x==159 || y==16 || y==111) c = 0xffff;
            if (x==1 || x==158 || y==17 || y==110) c = 0x07e0;
            if (x>=5 && x<155 && (y==39 || y==63 || y==87)) c = 0xffe0;
            if ((x>=8 && x<152) && !k && y!=16) c=0x04fa;
            if ((x>=5 && x<=15) || (x>=144 && x<=154))
                c = !k ? 0xffff : (y&1) ? 0 : 0x2dff;
            if (x>=69 && x<91 && k>=2 && k<=6) {
                unsigned offset = (x-69)/2;
                unsigned n = offset < 4 ? label/100 : offset < 8 ? label/10%10 : label%10;
                if ((numerals[n][k-2] << (offset%4)) & 4) c = 0xffff;
            }
            p[2*x] = c>>8;
            p[2*x+1] = c;
        }
        lcd_line(p,324);
    }
    if (!lcd_end()) return;
    lcd_enable_backlight();
    // Maintain normal thermal control, then return to the monitor.
    uint32_t start=platform_ticks_ms();
    while (platform_ticks_ms()-start < 180000u) {
        uint32_t t=platform_ticks_ms();
        fan_update();
        while (platform_ticks_ms()-t < FAN_PERIOD_MS) __asm volatile ("wfi");
    }
}
