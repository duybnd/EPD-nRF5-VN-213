#ifndef EPD_LIFECYCLE_H
#define EPD_LIFECYCLE_H

#include <stdbool.h>
#include <stdint.h>

#include "EPD_protocol.h"

typedef enum {
    EPD_LIFECYCLE_EFFECT_NONE = 0,
    EPD_LIFECYCLE_EFFECT_RESET,
    EPD_LIFECYCLE_EFFECT_TIMED_SLEEP,
    EPD_LIFECYCLE_EFFECT_OTA_RECOVERY,
    EPD_LIFECYCLE_EFFECT_RESET_SETTINGS,
    EPD_LIFECYCLE_EFFECT_CLEAR_USER_DATA,
} epd_lifecycle_effect_t;

typedef struct {
    bool reset;
    bool timed_sleep;
    bool ota_recovery;
    bool reset_settings;
    bool clear_user_data;
    uint8_t wake_mask;
    uint32_t minimum_sleep_seconds;
    uint32_t maximum_sleep_seconds;
} epd_lifecycle_capabilities_t;

typedef struct {
    epd_lifecycle_effect_t effect;
    uint8_t action;
    uint8_t wake_mask;
    uint32_t sleep_seconds;
} epd_lifecycle_plan_t;

epd_status_t epd_lifecycle_plan_request(
    uint8_t flags, const uint8_t *payload, uint16_t payload_length,
    const epd_lifecycle_capabilities_t *capabilities,
    epd_lifecycle_plan_t *plan);

#endif
