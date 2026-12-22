#pragma once

// STM32F103C6T6A, LQFP48. Desk charger with 8 MHz HSE.
#define PA(n) (n)
#define PB(n) (16 + (n))

// SPI1 SCK = PA5, MOSI = PA7. BL, RST, DC, CS are GPIO.
#define LCD_BL      PA(0)
#define LCD_BL_ON   1
#define LCD_BL_PERCENT 70   // TIM2_CH1 on PA0
#define LCD_SCK     PA(5)
#define LCD_MOSI    PA(7)
#define LCD_CS      PA(3)
#ifndef LCD_SWAP
#define LCD_SWAP    0
#endif
#if !LCD_SWAP
#define LCD_DC      PA(2)
#define LCD_RST     PA(1)
#else
#define LCD_DC      PA(1)
#define LCD_RST     PA(2)
#endif
#define LCD_WIDTH   160
#define LCD_HEIGHT  96       // measured 160 x 96, see docs/firmware/bench_monitor_20261222
#define LCD_ROTATION 180     // relative to the original landscape orientation
#define LCD_BASE_X  0
#define LCD_BASE_Y  (LCD_HEIGHT == 96 ? 16 : (132 - LCD_HEIGHT) / 2)
#if LCD_ROTATION == 180
// Offsets refer to the panel's visible area in this MADCTL orientation.
#define LCD_MADCTL  0x68
#define LCD_X0      LCD_BASE_X
#define LCD_Y0      LCD_BASE_Y
#elif LCD_ROTATION == 0
#define LCD_MADCTL  0xA8
#define LCD_X0      LCD_BASE_X
#define LCD_Y0      LCD_BASE_Y
#else
#error "Supported landscape rotations: 0, 180"
#endif
#define LCD_INVERT  0
#ifndef LCD_SPI_DIV
#define LCD_SPI_DIV 2  // 36 MHz overclock after init. Set 4 for 18 MHz.
#endif

// Verified PB6/PB7, 7-bit INA226 address. No general address scan.
#define INA_SCL PB(6)
#define INA_SDA PB(7)
#define INA_ADDR 0x40u
#define INA_SHUNT_UOHM 5000      // R005
#define INA_SIGN   1         // -1 for reversed Kelvin leads
#define FAN_PERIOD_MS  250   // fan control only
#define DISPLAY_FPS 60u

// Session energy. Ignore trickle noise without hiding the live U/I/P values.
#define ENERGY_RESET_MS 12000u  // reset both counters on the next wake after >12 s
#define ENERGY_MIN_MA      5u
#define ENERGY_MIN_MW     20u
#define ENERGY_MAX_GAP_MS 100u
#define SUMMARY_PAGE_MS 4000u  // alternate E and T even while output is off

// Display filtering in INA226 counts. At R005: 1.25 mV and 0.5 mA/count.
#define METER_ZERO_BUS_COUNTS   4u
#define METER_ZERO_SHUNT_COUNTS 2u
#define METER_STEP_BUS_COUNTS   40u  // 50 mV
#define METER_STEP_SHUNT_COUNTS 50u  // 25 mA
// Require BOTH channels to be low for the USB off-state display clamp.
#define METER_OFF_BUS_COUNTS    80u  // 100 mV
#define METER_OFF_SHUNT_COUNTS   4u  // 2 mA
#define METER_WAKE_BUS_COUNTS  100u  // 125 mV
#define METER_WAKE_SHUNT_COUNTS  6u  // 3 mA

// PA6 = VDDA -- NTC -- PA6 -- 10k -- GND. Hotter raises ADC1_IN6.
#define FAN_NTC_PIN  PA(6)
#define FAN_OFF_ADC  2300u
#define FAN_ON_ADC   2500u
#define FAN_FULL_ADC 3000u
#define FAN_KICK_MS   750u
#define FAN_MIN_PCT    60u
// Open fan header measured +4.89 V with PB8 high, PB9 low.
#ifndef FAN_ENABLE
#define FAN_ENABLE 1
#endif
#define FAN_POS PB(8)
#define FAN_NEG PB(9)
