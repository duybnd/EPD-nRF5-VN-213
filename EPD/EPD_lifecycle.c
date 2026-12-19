#include "EPD_lifecycle.h"

#include <string.h>

enum {
    EPD_SYSTEM_ACTION_RESET = 0x01,
    EPD_SYSTEM_ACTION_SLEEP = 0x02,
    EPD_SYSTEM_ACTION_OTA_RECOVERY = 0x04,
    EPD_SYSTEM_ACTION_RESET_SETTINGS = 0x05,
    EPD_SYSTEM_ACTION_CLEAR_USER_DATA = 0x06,
};

enum {
    EPD_SLEEP_WAKE_TIMER = 0x01,
    EPD_SLEEP_WAKE_BUTTON = 0x02,
};

static uint32_t read_u32_le(const uint8_t *value) {
    return (uint32_t)value[0] | ((uint32_t)value[1] << 8) |
           ((uint32_t)value[2] << 16) | ((uint32_t)value[3] << 24);
}

epd_status_t epd_lifecycle_plan_request(
    uint8_t flags, const uint8_t *payload, uint16_t payload_length,
    const epd_lifecycle_capabilities_t *capabilities,
    epd_lifecycle_plan_t *plan) {
    if (payload == NULL || payload_length == 0u ||
        capabilities == NULL || plan == NULL) {
        return EPD_STATUS_INVALID_REQUEST;
    }
    memset(plan, 0, sizeof(*plan));
    plan->action = payload[0];
    switch (plan->action) {
        case EPD_SYSTEM_ACTION_RESET:
            if (payload_length != 1u) return EPD_STATUS_INVALID_REQUEST;
            if (!capabilities->reset) return EPD_STATUS_UNSUPPORTED;
            plan->effect = EPD_LIFECYCLE_EFFECT_RESET;
            return EPD_STATUS_OK;
        case EPD_SYSTEM_ACTION_SLEEP: {
            uint8_t wake_mask;
            uint32_t seconds;
            if (!capabilities->timed_sleep) return EPD_STATUS_UNSUPPORTED;
            if (payload_length != 7u || payload[1] != 1u)
                return EPD_STATUS_INVALID_REQUEST;
            wake_mask = payload[2];
            if (wake_mask == 0u ||
                (wake_mask & (uint8_t)~(EPD_SLEEP_WAKE_TIMER |
                                        EPD_SLEEP_WAKE_BUTTON)) != 0u)
                return EPD_STATUS_INVALID_REQUEST;
            if ((wake_mask & (uint8_t)~capabilities->wake_mask) != 0u)
                return EPD_STATUS_UNSUPPORTED;
            seconds = read_u32_le(&payload[3]);
            if (seconds < capabilities->minimum_sleep_seconds ||
                seconds > capabilities->maximum_sleep_seconds)
                return EPD_STATUS_INVALID_REQUEST;
            plan->effect = EPD_LIFECYCLE_EFFECT_TIMED_SLEEP;
            plan->wake_mask = wake_mask;
            plan->sleep_seconds = seconds;
            return EPD_STATUS_OK;
        }
        case EPD_SYSTEM_ACTION_OTA_RECOVERY:
            if (payload_length != 1u) return EPD_STATUS_INVALID_REQUEST;
            if (!capabilities->ota_recovery) return EPD_STATUS_UNSUPPORTED;
            plan->effect = EPD_LIFECYCLE_EFFECT_OTA_RECOVERY;
            return EPD_STATUS_OK;
        case EPD_SYSTEM_ACTION_RESET_SETTINGS:
            if (payload_length != 1u) return EPD_STATUS_INVALID_REQUEST;
            if (!capabilities->reset_settings) return EPD_STATUS_UNSUPPORTED;
            if ((flags & EPD_REQUEST_FLAG_CONFIRM) == 0u)
                return EPD_STATUS_DENIED;
            plan->effect = EPD_LIFECYCLE_EFFECT_RESET_SETTINGS;
            return EPD_STATUS_OK;
        case EPD_SYSTEM_ACTION_CLEAR_USER_DATA:
            if (payload_length != 1u) return EPD_STATUS_INVALID_REQUEST;
            if (!capabilities->clear_user_data) return EPD_STATUS_UNSUPPORTED;
            if ((flags & EPD_REQUEST_FLAG_CONFIRM) == 0u)
                return EPD_STATUS_DENIED;
            plan->effect = EPD_LIFECYCLE_EFFECT_CLEAR_USER_DATA;
            return EPD_STATUS_OK;
        default:
            return EPD_STATUS_DENIED;
    }
}
