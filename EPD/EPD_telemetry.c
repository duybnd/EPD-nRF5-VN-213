#include "EPD_telemetry.h"

#include <string.h>

typedef struct {
    uint16_t flags;
    bool initialized;
    uint32_t boot_ms;
    uint32_t connection_sessions;
    uint32_t radio_maintenance_turns;
    uint32_t sleep_entries;
} epd_telemetry_state_t;

static epd_telemetry_state_t s_telemetry;

static void put_u16(uint8_t *output, uint16_t value) {
    output[0] = (uint8_t)value;
    output[1] = (uint8_t)(value >> 8);
}

static void put_u32(uint8_t *output, uint32_t value) {
    output[0] = (uint8_t)value;
    output[1] = (uint8_t)(value >> 8);
    output[2] = (uint8_t)(value >> 16);
    output[3] = (uint8_t)(value >> 24);
}

static void saturating_increment(uint32_t *value) {
    if (*value != UINT32_MAX) ++*value;
}

void epd_telemetry_init(uint16_t available_flags, uint32_t now_ms) {
    memset(&s_telemetry, 0, sizeof(s_telemetry));
    s_telemetry.flags =
        available_flags &
        (EPD_TELEMETRY_CONNECTION_SESSIONS |
         EPD_TELEMETRY_RADIO_MAINTENANCE |
         EPD_TELEMETRY_SLEEP_ENTRIES);
    s_telemetry.flags |= EPD_TELEMETRY_UPTIME;
    s_telemetry.boot_ms = now_ms;
    s_telemetry.initialized = true;
}

void epd_telemetry_connection_started(void) {
    if (s_telemetry.initialized &&
        (s_telemetry.flags & EPD_TELEMETRY_CONNECTION_SESSIONS) != 0u)
        saturating_increment(&s_telemetry.connection_sessions);
}

void epd_telemetry_radio_maintenance(void) {
    if (s_telemetry.initialized &&
        (s_telemetry.flags & EPD_TELEMETRY_RADIO_MAINTENANCE) != 0u)
        saturating_increment(&s_telemetry.radio_maintenance_turns);
}

void epd_telemetry_sleep_entered(void) {
    if (s_telemetry.initialized &&
        (s_telemetry.flags & EPD_TELEMETRY_SLEEP_ENTRIES) != 0u)
        saturating_increment(&s_telemetry.sleep_entries);
}

uint16_t epd_telemetry_encode(uint8_t *output, uint16_t output_size,
                              uint32_t now_ms) {
    if (output == NULL || output_size < EPD_TELEMETRY_WIRE_SIZE)
        return 0u;
    memset(output, 0, EPD_TELEMETRY_WIRE_SIZE);
    output[0] = 'I';
    output[1] = 'S';
    output[2] = 1u;
    output[3] = EPD_TELEMETRY_WIRE_SIZE;
    if (!s_telemetry.initialized) return EPD_TELEMETRY_WIRE_SIZE;
    put_u16(&output[4], s_telemetry.flags);
    put_u32(&output[8], now_ms - s_telemetry.boot_ms);
    put_u32(&output[12], s_telemetry.connection_sessions);
    put_u32(&output[40], s_telemetry.radio_maintenance_turns);
    put_u32(&output[48], s_telemetry.sleep_entries);
    return EPD_TELEMETRY_WIRE_SIZE;
}
