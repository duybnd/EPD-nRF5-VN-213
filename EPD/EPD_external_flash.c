#include "EPD_external_flash.h"

#include "EPD_board.h"
#include "nrf.h"
#include "nrf_delay.h"
#include "nrf_error.h"
#include "nrf_gpio.h"

#if defined(EPD_BOARD_NRF52811_AESL)

#define EPD_FLASH_PAGE_SIZE 256u
#define EPD_FLASH_SECTOR_SIZE 4096u

static uint8_t s_session_depth;
static uint32_t s_last_error = NRF_SUCCESS;

static void half_period(void) {
    for (volatile uint32_t i = 0u; i < 2u; ++i) __asm volatile ("nop");
}

static void chip_select(bool active) {
    if (active)
        nrf_gpio_pin_clear(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CS_PIN);
    else
        nrf_gpio_pin_set(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CS_PIN);
    half_period();
}

static uint8_t spi_byte(uint8_t tx) {
    uint8_t rx = 0u;
    for (uint8_t bit = 0u; bit < 8u; ++bit) {
        if ((tx & 0x80u) != 0u)
            nrf_gpio_pin_set(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MOSI_PIN);
        else
            nrf_gpio_pin_clear(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MOSI_PIN);
        tx <<= 1;
        half_period();
        nrf_gpio_pin_set(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_SCLK_PIN);
        half_period();
        rx = (uint8_t)(rx << 1);
        if (nrf_gpio_pin_read(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MISO_PIN) != 0u)
            rx |= 1u;
        nrf_gpio_pin_clear(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_SCLK_PIN);
    }
    return rx;
}

static void bus_open(void) {
    nrf_gpio_pin_set(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CS_PIN);
    nrf_gpio_pin_clear(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_SCLK_PIN);
    nrf_gpio_pin_clear(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MOSI_PIN);
    nrf_gpio_cfg_output(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CS_PIN);
    nrf_gpio_cfg_output(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_SCLK_PIN);
    nrf_gpio_cfg_output(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MOSI_PIN);
    nrf_gpio_cfg_input(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MISO_PIN,
                       NRF_GPIO_PIN_NOPULL);
}

static void bus_close(void) {
    nrf_gpio_pin_set(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CS_PIN);
    nrf_gpio_cfg_default(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CS_PIN);
    nrf_gpio_cfg_default(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MISO_PIN);
    nrf_gpio_cfg_default(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_SCLK_PIN);
    nrf_gpio_cfg_default(EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_MOSI_PIN);
}

static void simple_command(uint8_t command) {
    chip_select(true);
    (void)spi_byte(command);
    chip_select(false);
}

static uint8_t read_status(void) {
    uint8_t status;
    chip_select(true);
    (void)spi_byte(0x05u);
    status = spi_byte(0u);
    chip_select(false);
    return status;
}

static uint32_t read_jedec_id(void) {
    uint32_t id;
    chip_select(true);
    (void)spi_byte(0x9Fu);
    id = (uint32_t)spi_byte(0u) << 16;
    id |= (uint32_t)spi_byte(0u) << 8;
    id |= spi_byte(0u);
    chip_select(false);
    return id;
}

static void send_address(uint8_t command, uint32_t address) {
    (void)spi_byte(command);
    (void)spi_byte((uint8_t)(address >> 16));
    (void)spi_byte((uint8_t)(address >> 8));
    (void)spi_byte((uint8_t)address);
}

static bool range_valid(uint32_t address, uint32_t length) {
    return length != 0u &&
        address < EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CAPACITY &&
        length <= EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_CAPACITY - address;
}

static bool wait_ready(uint32_t poll_limit) {
    while (poll_limit-- != 0u) {
        if ((read_status() & 0x01u) == 0u) return true;
        nrf_delay_us(100u);
    }
    s_last_error = NRF_ERROR_TIMEOUT;
    return false;
}

static bool write_enable(void) {
    simple_command(0x06u);
    if ((read_status() & 0x02u) != 0u) return true;
    s_last_error = NRF_ERROR_INVALID_STATE;
    return false;
}

bool epd_external_flash_begin(void) {
    if (s_session_depth != 0u) {
        if (s_session_depth == UINT8_MAX) {
            s_last_error = NRF_ERROR_NO_MEM;
            return false;
        }
        s_session_depth++;
        s_last_error = NRF_SUCCESS;
        return true;
    }
    bus_open();
    simple_command(0xABu);
    nrf_delay_us(50u);
    if (read_jedec_id() != EPD_BOARD_NRF52811_AESL_EXTERNAL_FLASH_JEDEC_ID) {
        simple_command(0xB9u);
        bus_close();
        s_last_error = NRF_ERROR_NOT_FOUND;
        return false;
    }
    s_session_depth = 1u;
    s_last_error = NRF_SUCCESS;
    return true;
}

void epd_external_flash_end(void) {
    if (s_session_depth == 0u) return;
    s_session_depth--;
    if (s_session_depth != 0u) return;
    simple_command(0xB9u);
    bus_close();
}

bool epd_external_flash_read(uint32_t address, void *data, uint32_t length) {
    uint8_t *output = data;
    if (s_session_depth == 0u || data == NULL ||
        !range_valid(address, length)) {
        s_last_error = NRF_ERROR_INVALID_PARAM;
        return false;
    }
    chip_select(true);
    send_address(0x03u, address);
    while (length-- != 0u) *output++ = spi_byte(0u);
    chip_select(false);
    s_last_error = NRF_SUCCESS;
    return true;
}

bool epd_external_flash_program(uint32_t address, const void *data,
                                uint16_t length) {
    const uint8_t *input = data;
    if (s_session_depth == 0u || data == NULL ||
        !range_valid(address, length) || length > EPD_FLASH_PAGE_SIZE ||
        (address / EPD_FLASH_PAGE_SIZE) !=
            ((address + length - 1u) / EPD_FLASH_PAGE_SIZE)) {
        s_last_error = NRF_ERROR_INVALID_PARAM;
        return false;
    }
    if (!wait_ready(2000u) || !write_enable()) return false;
    chip_select(true);
    send_address(0x02u, address);
    while (length-- != 0u) (void)spi_byte(*input++);
    chip_select(false);
    if (!wait_ready(2000u)) return false;
    s_last_error = NRF_SUCCESS;
    return true;
}

bool epd_external_flash_erase_sector(uint32_t address) {
    if (s_session_depth == 0u ||
        (address & (EPD_FLASH_SECTOR_SIZE - 1u)) != 0u ||
        !range_valid(address, EPD_FLASH_SECTOR_SIZE)) {
        s_last_error = NRF_ERROR_INVALID_PARAM;
        return false;
    }
    if (!wait_ready(2000u) || !write_enable()) return false;
    chip_select(true);
    send_address(0x20u, address);
    chip_select(false);
    if (!wait_ready(20000u)) return false;
    s_last_error = NRF_SUCCESS;
    return true;
}

uint32_t epd_external_flash_last_error(void) {
    return s_last_error;
}

#else

bool epd_external_flash_begin(void) { return false; }
void epd_external_flash_end(void) {}
bool epd_external_flash_read(uint32_t address, void *data, uint32_t length) {
    (void)address; (void)data; (void)length; return false;
}
bool epd_external_flash_program(uint32_t address, const void *data,
                                uint16_t length) {
    (void)address; (void)data; (void)length; return false;
}
bool epd_external_flash_erase_sector(uint32_t address) {
    (void)address; return false;
}
uint32_t epd_external_flash_last_error(void) { return 0u; }

#endif
