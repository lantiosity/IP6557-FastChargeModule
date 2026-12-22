#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum { METER_OFFLINE, METER_INVALID, METER_VALID } MeterStatus;
enum { METER_FILTER_LENGTH = 7 };
typedef struct {
    uint16_t raw, prior, shown;
    uint8_t rising, falling;
    uint16_t window[METER_FILTER_LENGTH];
    unsigned sum, next;
    int32_t quiet_q8;
} MeterReading;

typedef struct {
    uint32_t mwh, remainder_uj, fraction;
    uint32_t last_ms, off_since, previous_power;
    bool valid, off, pending, wh;
    char text[7];
    uint32_t seconds, page_start;
    uint16_t sub_ms;
    bool show_time;
    char duration[10]; // HH:MM:SS, expanding to HHH:MM:SS
} EnergyState;

typedef struct {
    int32_t mv, ma, mw;
    MeterStatus status;
    char text[3][7]; // five digits, one decimal point, NUL
    MeterReading bus, shunt;
    bool output_off;
    uint32_t energy_power; // median bus * shunt codes, qualified for integration
    EnergyState energy;
} Meter;

void meter_sample(Meter *m);
void meter_format_reading(char out[7], int32_t numerator, uint32_t denominator);
