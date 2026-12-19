#include "EPD_status.h"

#include "EPD_driver.h"
#include "EPD_board.h"
#include "nrf_delay.h"

#if defined(EPD_BOARD_NRF52811_AESL)
#include "nrf.h"
#include "nrf_gpio.h"

static void rgb_apply(uint8_t red, uint8_t green, uint8_t blue) {
    const uint32_t pins[3] = {
        EPD_BOARD_NRF52811_AESL_LED_RED_PIN,
        EPD_BOARD_NRF52811_AESL_LED_GREEN_PIN,
        EPD_BOARD_NRF52811_AESL_LED_BLUE_PIN,
    };
    const uint8_t values[3] = {red, green, blue};
    for (uint8_t i = 0u; i < 3u; ++i) {
        nrf_gpio_cfg_output(pins[i]);
        if (values[i] != 0u)
            nrf_gpio_pin_clear(pins[i]);
        else
            nrf_gpio_pin_set(pins[i]);
    }
}

static void rgb_off(void) {
    rgb_apply(0u, 0u, 0u);
}
#endif

void epd_status_trigger(epd_status_scene_t scene) {
#if defined(EPD_BOARD_NRF52811_AESL)
    uint8_t red = 0u, green = 0u, blue = 0u;
    switch (scene) {
        case EPD_STATUS_SCENE_CONNECTED:
            green = 1u;
            break;
        case EPD_STATUS_SCENE_TRANSFER:
            blue = 1u;
            break;
        case EPD_STATUS_SCENE_REFRESH:
            blue = 1u;
            break;
        case EPD_STATUS_SCENE_ERROR:
            red = 1u;
            break;
        case EPD_STATUS_SCENE_SUCCESS:
            green = 1u;
            break;
        default:
            break;
    }
    rgb_apply(red, green, blue);
    nrf_delay_ms(120u);
    rgb_off();
#else
    uint8_t pulses;
    switch (scene) {
        case EPD_STATUS_SCENE_CONNECTED:
            pulses = 1u;
            break;
        case EPD_STATUS_SCENE_TRANSFER:
        case EPD_STATUS_SCENE_ERROR:
            pulses = 2u;
            break;
        case EPD_STATUS_SCENE_REFRESH:
        case EPD_STATUS_SCENE_SUCCESS:
            pulses = 3u;
            break;
        default:
            pulses = 0u;
            break;
    }
    while (pulses-- != 0u) {
        EPD_LED_BLINK();
    }
#endif
}
