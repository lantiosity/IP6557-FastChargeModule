#include "platform.h"
#include "fan.h"

#define REG(a) (*(volatile uint32_t *)(a))
#define RCC_CR   REG(0x40021000u)
#define RCC_CFGR REG(0x40021004u)
#define DWT_CNT  REG(0xE0001004u)

int main(void);
#ifdef __ARMCC_VERSION
// MicroLIB resets SP to this symbol before entering main().
__asm(".global __initial_sp\n.equ __initial_sp, 0x20002800\n");
#endif
static volatile uint32_t ms;
uint32_t platform_core_mhz;

static void fault(void) { for (;;) {} }
static void systick(void) {
    ++ms;
#if FAN_ENABLE
    fan_tick(ms);
#endif
}

void Reset_Handler(void) {
#ifdef __ARMCC_VERSION
    extern void __main(void);
    __main();
#else
    extern uint32_t _data_load, _data, _edata, _bss, _ebss;
    uint32_t *src = &_data_load;
    for (uint32_t *p = &_data; p < &_edata;) *p++ = *src++;
    for (uint32_t *p = &_bss; p < &_ebss;) *p++ = 0;
    main();
#endif
    fault();
}

typedef void (*Vector)(void);
__attribute__((used, section("RESET")))
const Vector vectors[16 + 43] = {
    (Vector)0x20002800u, Reset_Handler, fault, fault, fault, fault, fault,
    0, 0, 0, 0, fault, fault, 0, fault, systick,
    [16 ... 58] = fault
};

void platform_gpio(unsigned pin, unsigned mode, bool high) {
    platform_set(pin, high);
    unsigned shift = (pin & 7) * 4;
    volatile uint32_t *cfg = &platform_port(pin)->cfg[(pin >> 3) & 1];
    *cfg = (*cfg & ~(15u << shift)) | (mode << shift);
}

void platform_init(void) {
    REG(0xE000ED08u) = 0x08000000u; // VTOR
    REG(0x40022000u) = 0x12;        // flash prefetch, two wait states
    RCC_CR |= 1u << 16; // HSE: 8 MHz quartz
    for (unsigned n = 0; n < 200000 && !(RCC_CR & (1u << 17)); ++n) {}
    // Normal: HSE 8 MHz x9 = 72 MHz. Fallback: HSI/2 x16 = 64 MHz.
    // APB1 /2 (TIM2 clock x2), APB2 /1, ADC /6 in both cases.
    bool hse = (RCC_CR & (1u << 17)) != 0;
    uint32_t pll = hse ? (1u << 16) | (7u << 18) : (14u << 18);
    RCC_CFGR = pll | (4u << 8) | (2u << 14);
    RCC_CR |= 1u << 24;
    while (!(RCC_CR & (1u << 25))) {}
    RCC_CFGR |= 2;
    while ((RCC_CFGR & 12u) != 8u) {}
    platform_core_mhz = hse ? 72u : 64u;
    REG(0x40021018u) |= (1u << 12) | (1u << 3) | (1u << 2); // SPI1 + B + A

    REG(0xE000EDFCu) |= 1u << 24;
    DWT_CNT = 0;
    REG(0xE0001000u) |= 1;
    REG(0xE000E014u) = platform_core_mhz * 1000u - 1;
    REG(0xE000E018u) = 0;
    REG(0xE000E010u) = 7;
}

void platform_delay_us(uint32_t us) {
    uint32_t start = DWT_CNT;
    uint32_t cycles = us * platform_core_mhz;
    while ((uint32_t)(DWT_CNT - start) < cycles) {}
}

uint32_t platform_ticks_ms(void) { return ms; }
