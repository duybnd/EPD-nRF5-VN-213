#ifndef EPD_MONOTONIC_CLOCK_H
#define EPD_MONOTONIC_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t last_tick;
    uint32_t counter_mask;
    uint32_t ticks_per_second;
    uint32_t second_remainder;
    uint32_t millisecond_remainder;
    bool initialized;
} epd_monotonic_clock_t;

typedef struct {
    uint32_t ticks;
    uint32_t seconds;
    uint32_t milliseconds;
} epd_elapsed_time_t;

bool epd_monotonic_clock_init(epd_monotonic_clock_t *clock,
                              uint32_t current_tick,
                              uint32_t ticks_per_second,
                              uint8_t counter_bits);
epd_elapsed_time_t epd_monotonic_clock_sample(epd_monotonic_clock_t *clock,
                                               uint32_t current_tick);
void epd_monotonic_clock_rebase_wall(epd_monotonic_clock_t *clock);

#endif
