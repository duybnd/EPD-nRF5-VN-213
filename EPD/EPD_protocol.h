#ifndef EPD_PROTOCOL_H
#define EPD_PROTOCOL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define EPD_PROTOCOL_V2_HEADER_SIZE 3u
#define EPD_REQUEST_FLAG_CONFIRM 0x01u
#define EPD_REQUEST_FLAG_FORCE 0x02u

typedef enum {
    EPD_STATUS_OK = 0x00,
    EPD_STATUS_UNKNOWN_COMMAND = 0x01,
    EPD_STATUS_UNSUPPORTED = 0x02,
    EPD_STATUS_INVALID_REQUEST = 0x03,
    EPD_STATUS_INVALID_STATE = 0x04,
    EPD_STATUS_BUSY = 0x05,
    EPD_STATUS_NOT_FOUND = 0x07,
    EPD_STATUS_NO_SPACE = 0x08,
    EPD_STATUS_CHECKSUM_ERROR = 0x09,
    EPD_STATUS_INCOMPATIBLE = 0x0A,
    EPD_STATUS_IO_ERROR = 0x0B,
    EPD_STATUS_PERSISTENCE_ERROR = 0x0C,
    EPD_STATUS_DENIED = 0x0D,
    EPD_STATUS_CANCELLED = 0x0F,
} epd_status_t;

typedef struct {
    uint8_t opcode;
    uint8_t transaction_id;
    uint8_t flags;
    const uint8_t *payload;
    uint16_t payload_length;
} epd_protocol_request_t;

typedef struct {
    uint8_t object_type;
    uint8_t format;
    uint8_t segment_count;
    uint8_t black_mask;
    uint32_t total_size;
    uint32_t expected_crc;
    uint32_t segment_size[2];
} epd_transfer_descriptor_t;

epd_status_t epd_protocol_parse_request(
    const uint8_t *packet, uint16_t packet_length,
    epd_protocol_request_t *request);
epd_status_t epd_transfer_descriptor_decode(
    const uint8_t *payload, uint16_t payload_length,
    epd_transfer_descriptor_t *descriptor);
bool epd_transfer_descriptor_matches(
    const epd_transfer_descriptor_t *descriptor,
    uint8_t expected_format, uint8_t expected_segments,
    uint32_t expected_size);
uint16_t epd_read_u16_le(const uint8_t *data);
uint32_t epd_read_u32_le(const uint8_t *data);
void epd_write_u16_le(uint8_t *data, uint16_t value);
void epd_write_u32_le(uint8_t *data, uint32_t value);
uint32_t epd_crc32_update(uint32_t crc, const uint8_t *data,
                          uint16_t length);
uint16_t epd_crc16_ccitt_update(uint16_t crc, const void *data,
                                size_t length);

#endif
