#include "platform.h"
#include "lcd.h"

#define SPI_CR1 (*(volatile uint32_t *)0x40013000u)
#define SPI_SR  (*(volatile uint32_t *)0x40013008u)
#define SPI_DR  (*(volatile uint8_t *)0x4001300Cu)

_Static_assert(LCD_X0 >= 0 && LCD_Y0 >= 0 &&
               LCD_X0 + LCD_WIDTH <= 162 && LCD_Y0 + LCD_HEIGHT <= 132, "ST7735 window");

static void send(bool data, const uint8_t *bytes, unsigned count) {
    platform_set(LCD_DC, data);
    for (unsigned i = 0; i < count; ++i) {
        while (!(SPI_SR & 2)) {}
        SPI_DR = bytes[i];
    }
    while (!(SPI_SR & 2) || (SPI_SR & 128)) {}
}

static void cmd(uint8_t c) { send(false, &c, 1); }

// MADCTL.MV exchanges the controller's 132 columns and 162 rows.
// Clear the margins as well so no uninitialized pixels reach the glass.
static void clear_gram(void) {
    static const uint8_t col[] = {0, 0, 0, 161};
    static const uint8_t row[] = {0, 0, 0, 131};
    static const uint8_t black[54] = {0};
    cmd(0x2A);
    send(true, col, sizeof col);
    cmd(0x2B);
    send(true, row, sizeof row);
    cmd(0x2C);
    for (unsigned n = 0; n < 162u * 132u * 2u / sizeof black; ++n)
        send(true, black, sizeof black);
}

void lcd_init(void) {
    platform_gpio(LCD_BL, 2, !LCD_BL_ON);
    platform_gpio(LCD_CS, 2, true);
    platform_gpio(LCD_DC, 2, true);
    platform_gpio(LCD_RST, 2, true);
    platform_gpio(LCD_SCK, 11, true);
    platform_gpio(LCD_MOSI, 11, false);
    // Always initialize the panel at APB2 /4, mode 3, TX only.
    SPI_CR1 = (3u << 14) | (3u << 8) | (1u << 6) | (1u << 3) | (1u << 2) | 3u;
    platform_delay_us(10000);
    platform_set(LCD_RST, false);
    platform_delay_us(20000);
    platform_set(LCD_RST, true);
    platform_delay_us(150000);
    platform_set(LCD_CS, false);
    cmd(0x11);
    platform_delay_us(150000);
    static const uint8_t init[] = {
        0xB1,3, 0x05,0x3C,0x3C,
        0xB2,3, 0x05,0x3C,0x3C,
        0xB3,6, 0x05,0x3C,0x3C,0x05,0x3C,0x3C,
        0xB4,1, 0x03,
        0xC0,3, 0xA2,0x02,0x84,
        0xC1,1, 0xC5,
        0xC2,2, 0x0A,0x00,
        0xC3,2, 0x8A,0x2A,
        0xC4,2, 0x8A,0xEE,
        0xC5,1, 0x0E,
        0x36,1, LCD_MADCTL,
        0x3A,1, 0x05
    };
    for (unsigned i = 0; i < sizeof init;) {
        cmd(init[i++]);
        unsigned count = init[i++];
        send(true, init + i, count);
        i += count;
    }
    cmd(LCD_INVERT ? 0x21 : 0x20);
    cmd(0x13);
    clear_gram();
    cmd(0x29);
    platform_set(LCD_CS, true);
    platform_delay_us(20000);
    _Static_assert(LCD_SPI_DIV == 4 || LCD_SPI_DIV == 2, "Invalid SPI divider");
#if LCD_SPI_DIV == 2
    SPI_CR1 &= ~(1u << 6);  // Disable SPI while changing BR.
    SPI_CR1 &= ~(7u << 3);
    SPI_CR1 |= 1u << 6;
#endif
}

// SPI1_TX = DMA1 channel 3. The source stays owned by DMA until the
// next lcd_line returns. SPI commands use the same 8-bit data format.
#define DMA_REG(offset) (*(volatile uint32_t *)(0x40020000u + (offset)))
#define DMA_CCR3 DMA_REG(0x30)
#define DMA_NDTR3 DMA_REG(0x34)
#define DMA_PAR3 DMA_REG(0x38)
#define DMA_MAR3 DMA_REG(0x3c)
#define SPI_CR2 (*(volatile uint32_t *)0x40013004u)
static bool failed;

void lcd_raw_window(unsigned x, unsigned y, unsigned w, unsigned h) {
    const uint8_t col[] = {0, x, 0, x+w-1};
    const uint8_t row[] = {0, y, 0, y+h-1};
    *(volatile uint32_t *)0x40021014u |= 1; // RCC_AHBENR.DMA1EN
    failed = false;
    platform_set(LCD_CS, false);
    cmd(0x2A);
    send(true, col, 4);
    cmd(0x2B);
    send(true, row, 4);
    cmd(0x2C);
    platform_set(LCD_DC, true);
    DMA_PAR3 = 0x4001300cu;
    SPI_CR2 = 2; // TXDMAEN
}

void lcd_window(unsigned x, unsigned y, unsigned w, unsigned h) {
    lcd_raw_window(x+LCD_X0, y+LCD_Y0, w, h);
}

static void finish_line(void) {
    if (!(DMA_CCR3 & 1)) return;
    uint32_t start = platform_ticks_ms();
    while (!(DMA_REG(0) & (1u << 9))) { // TCIF3
        if ((DMA_REG(0) & (1u << 11)) || platform_ticks_ms() - start >= 3) {
            failed = true;
            break;
        }
    }
    DMA_CCR3 = 0;
    DMA_REG(4) = 15u << 8; // IFCR
}

void lcd_line(const uint8_t *pixels, unsigned bytes) {
    finish_line();
    if (failed) return;
    DMA_MAR3 = (uint32_t)(uintptr_t)pixels;
    DMA_NDTR3 = bytes;
    __asm volatile ("dmb" ::: "memory");
    DMA_CCR3 = (1u << 7) | (1u << 4) | 1u; // MINC, memory to SPI, EN
}

bool lcd_end(void) {
    finish_line();
    SPI_CR2 = 0;
    while (!(SPI_SR & 2) || (SPI_SR & 128)) {}
    platform_set(LCD_CS, true);
    return !failed;
}

void lcd_enable_backlight(void) {
    static bool lit;
    if (!lit) {
        lit = true;
#if LCD_BL == PA(0)
        _Static_assert(LCD_BL_PERCENT <= 100, "PWM brightness");
        volatile uint32_t *tim2 = (volatile uint32_t *)0x40000000u;
        *(volatile uint32_t *)0x4002101Cu |= 1; // APB1ENR
        tim2[0x28/4] = platform_core_mhz * 5u - 1;  // 200 kHz counter, PWM 2 kHz
        tim2[0x2C/4] = 99;   // ARR
        tim2[0x34/4] = LCD_BL_PERCENT;
        tim2[0x18/4] = 0x68; // PWM1, preload
        tim2[0x20/4] = LCD_BL_ON ? 1 : 3;
        tim2[0x14/4] = 1;    // update
        tim2[0] = 1;
        platform_gpio(LCD_BL, 10, false);
#else
        platform_set(LCD_BL, LCD_BL_ON);
#endif
    }
}
