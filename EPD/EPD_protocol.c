#include "EPD_protocol.h"

#include <string.h>

epd_status_t epd_protocol_parse_request(
    const uint8_t *packet, uint16_t packet_length,
    epd_protocol_request_t *request) {
    if (packet == NULL || request == NULL ||
        packet_length < EPD_PROTOCOL_V2_HEADER_SIZE) {
        return EPD_STATUS_INVALID_REQUEST;
    }
    if (packet[1] == 0u ||
        (packet[2] & (uint8_t)~(EPD_REQUEST_FLAG_CONFIRM |
                                EPD_REQUEST_FLAG_FORCE)) != 0u) {
        return EPD_STATUS_INVALID_REQUEST;
    }
    request->opcode = packet[0];
    request->transaction_id = packet[1];
    request->flags = packet[2];
    request->payload = &packet[EPD_PROTOCOL_V2_HEADER_SIZE];
    request->payload_length =
        (uint16_t)(packet_length - EPD_PROTOCOL_V2_HEADER_SIZE);
    return EPD_STATUS_OK;
}

uint16_t epd_read_u16_le(const uint8_t *data) {
    return data == NULL ? 0u :
        (uint16_t)((uint16_t)data[0] | ((uint16_t)data[1] << 8));
}

uint32_t epd_read_u32_le(const uint8_t *data) {
    return data == NULL ? 0u :
        (uint32_t)data[0] | ((uint32_t)data[1] << 8) |
        ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
}

void epd_write_u16_le(uint8_t *data, uint16_t value) {
    if (data == NULL) return;
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
}

void epd_write_u32_le(uint8_t *data, uint32_t value) {
    if (data == NULL) return;
    data[0] = (uint8_t)value;
    data[1] = (uint8_t)(value >> 8);
    data[2] = (uint8_t)(value >> 16);
    data[3] = (uint8_t)(value >> 24);
}

epd_status_t epd_transfer_descriptor_decode(
    const uint8_t *payload, uint16_t payload_length,
    epd_transfer_descriptor_t *descriptor) {
    uint32_t segment_total;
    if (payload == NULL || descriptor == NULL || payload_length < 20u) {
        return EPD_STATUS_INVALID_REQUEST;
    }
    memset(descriptor, 0, sizeof(*descriptor));
    descriptor->object_type = payload[0];
    descriptor->format = payload[1];
    descriptor->segment_count = payload[2];
    descriptor->black_mask = payload[3];
    descriptor->total_size = epd_read_u32_le(&payload[4]);
    descriptor->expected_crc = epd_read_u32_le(&payload[8]);
    descriptor->segment_size[0] = epd_read_u32_le(&payload[12]);
    descriptor->segment_size[1] = epd_read_u32_le(&payload[16]);
    if (descriptor->segment_count == 0u ||
        descriptor->segment_count > 2u ||
        descriptor->total_size == 0u ||
        descriptor->segment_size[0] > descriptor->total_size ||
        (descriptor->segment_count == 1u &&
         descriptor->segment_size[1] != 0u) ||
        (descriptor->segment_count == 2u &&
         descriptor->segment_size[1] >
             descriptor->total_size - descriptor->segment_size[0])) {
        return EPD_STATUS_INVALID_REQUEST;
    }
    segment_total = descriptor->segment_size[0] +
        (descriptor->segment_count == 2u ?
         descriptor->segment_size[1] : 0u);
    return segment_total == descriptor->total_size ?
        EPD_STATUS_OK : EPD_STATUS_INVALID_REQUEST;
}

bool epd_transfer_descriptor_matches(
    const epd_transfer_descriptor_t *descriptor,
    uint8_t expected_format, uint8_t expected_segments,
    uint32_t expected_size) {
    return descriptor != NULL &&
        descriptor->format == expected_format &&
        descriptor->segment_count == expected_segments &&
        descriptor->total_size == expected_size;
}

uint32_t epd_crc32_update(uint32_t crc, const uint8_t *data,
                          uint16_t length) {
    if (data == NULL && length != 0u) return crc;
    while (length-- > 0u) {
        uint8_t bit;
        crc ^= *data++;
        for (bit = 0u; bit < 8u; bit++) {
            crc = (crc >> 1) ^
                  (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
        }
    }
    return crc;
}

uint16_t epd_crc16_ccitt_update(uint16_t crc, const void *data,
                                size_t length) {
    const uint8_t *bytes = data;
    while (length-- != 0u) {
        uint8_t x = (uint8_t)((crc >> 8) ^ *bytes++);
        x ^= x >> 4;
        crc = (uint16_t)((crc << 8) ^ ((uint16_t)x << 12) ^
                          ((uint16_t)x << 5) ^ x);
    }
    return crc;
}
