#include "platform.h"
#include "fan.h"
#include "fan_control.h"

#define REG(a) (*(volatile uint32_t *)(a))
#define ADC_SR    REG(0x40012400u)
#define ADC_CR2   REG(0x40012408u)
#define ADC_SMPR2 REG(0x40012410u)
#define ADC_SQR3  REG(0x40012434u)

FanState fan;
static bool ready;

#if FAN_ENABLE
_Static_assert(FAN_POS != FAN_NEG, "L9110 inputs must differ");
static volatile uint32_t duty_ticks, last_ms;
static volatile bool armed;
volatile uint32_t fan_output_pct;

// Run from the existing 1 kHz SysTick. No TIM4 required on the F103C6.
// Only the forward input can ever go high. Latch duty at a period boundary.
void fan_tick(uint32_t now) {
    static uint32_t phase, width;
    if (!armed) return;
    if (!phase) {
        width = now - last_ms > 4 * FAN_PERIOD_MS ? 20 : duty_ticks;
        fan_output_pct = width * 5;
        platform_set(FAN_POS, width != 0);
    } else if (phase == width) {
        platform_set(FAN_POS, false);
    }
    if (++phase == 20) phase = 0;
}
#endif

static bool adc_init(void) {
    REG(0x40021018u) |= 1u << 9; // ADC1EN. PCLK2 / 6 set in platform_init.
    REG(0x4002100cu) |= 1u << 9;
    REG(0x4002100cu) &= ~(1u << 9);
    ADC_SMPR2 = 7u << 18; // PA6, 239.5 cycles
    ADC_SQR3 = 6;
    ADC_CR2 = 1;
    platform_delay_us(10);
    for (uint32_t bit = 8; bit >= 4; bit >>= 1) {
        ADC_CR2 |= bit; // RSTCAL then CAL
        uint32_t start = platform_ticks_ms();
        while (ADC_CR2 & bit) if (platform_ticks_ms() - start >= 3) return false;
    }
    ADC_CR2 = (15u << 17) | 1u; // EXTTRIG, EXTSEL=SWSTART, ADON
    return true;
}

static uint32_t average(void) {
    uint32_t sum = 0;
    for (unsigned n = 0; n < 17; ++n) {
        ADC_CR2 |= 1u << 22;
        uint32_t start = platform_ticks_ms();
        while (!(ADC_SR & 2u)) {
            if (platform_ticks_ms() - start >= 2) {
                ready = false;
                return 0;
            }
        }
        uint32_t sample = REG(0x4001244cu);
        if (n) sum += sample;
    }
    return (sum + 8) / 16;
}

void fan_update(void) {
    if (!ready) ready = adc_init();
    uint32_t adc = ready ? average() : 0;
    uint32_t now = platform_ticks_ms();
    fan_control(&fan, adc, now);
#if FAN_ENABLE
    duty_ticks = fan.demand_pct / 5;
    last_ms = now;
#endif
}

void fan_init(void) {
    platform_gpio(FAN_NTC_PIN, 0, false);
#if FAN_ENABLE
    platform_gpio(FAN_NEG, 2, false);
    platform_gpio(FAN_POS, 2, false);
#endif
    fan_update();
#if FAN_ENABLE
    armed = true;
#endif
}
