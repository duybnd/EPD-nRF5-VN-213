#ifndef EPD_EXTERNAL_STORE_H
#define EPD_EXTERNAL_STORE_H

#include <stdbool.h>
#include <stdint.h>

#define EPD_EXTERNAL_STORE_SLOT_COUNT 8u
#define EPD_EXTERNAL_STORE_MAX_SIZE 57344u

typedef enum {
    EPD_EXTERNAL_STORE_OK = 0,
    EPD_EXTERNAL_STORE_BAD_ARGUMENT,
    EPD_EXTERNAL_STORE_NO_SPACE,
    EPD_EXTERNAL_STORE_NOT_FOUND,
    EPD_EXTERNAL_STORE_IO_ERROR,
    EPD_EXTERNAL_STORE_BUSY,
    EPD_EXTERNAL_STORE_CRC_ERROR,
} epd_external_store_result_t;

typedef struct {
    uint32_t payload_size;
    uint32_t payload_crc;
    uint8_t format;
    bool present;
} epd_external_store_info_t;

bool epd_external_store_init(void);
epd_external_store_result_t epd_external_store_begin(
    uint8_t slot, uint8_t format, uint32_t payload_size);
epd_external_store_result_t epd_external_store_append(
    const uint8_t *data, uint16_t length);
epd_external_store_result_t epd_external_store_commit(void);
void epd_external_store_abort(void);
epd_external_store_result_t epd_external_store_get(
    uint8_t slot, epd_external_store_info_t *info);
epd_external_store_result_t epd_external_store_read(
    uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length);
epd_external_store_result_t epd_external_store_delete(uint8_t slot);
bool epd_external_store_busy(void);

#endif
