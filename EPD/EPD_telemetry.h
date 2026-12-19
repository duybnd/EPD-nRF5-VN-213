#ifndef EPD_TELEMETRY_H
#define EPD_TELEMETRY_H

#include <stdbool.h>
#include <stdint.h>

#define EPD_TELEMETRY_CONNECTION_SESSIONS 1u << 1
#define EPD_TELEMETRY_RADIO_MAINTENANCE 1u << 2
#define EPD_TELEMETRY_SLEEP_ENTRIES 1u << 3
#define EPD_TELEMETRY_UPTIME 1u << 4
#define EPD_TELEMETRY_WIRE_SIZE 52u

void epd_telemetry_init(uint16_t available_flags, uint32_t now_ms);
void epd_telemetry_connection_started(void);
void epd_telemetry_radio_maintenance(void);
void epd_telemetry_sleep_entered(void);
uint16_t epd_telemetry_encode(uint8_t *output, uint16_t output_size,
                              uint32_t now_ms);

#endif
