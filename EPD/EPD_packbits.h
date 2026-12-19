#ifndef EPD_PACKBITS_H
#define EPD_PACKBITS_H

#include <stdbool.h>
#include <stdint.h>

typedef bool (*epd_packbits_sink_t)(void *context,
                                    const uint8_t *data,
                                    uint16_t length);

bool epd_packbits_validate_block(const uint8_t *source,
                                 uint8_t source_length,
                                 uint16_t decoded_length);
bool epd_packbits_stream_block(const uint8_t *source,
                               uint8_t source_length,
                               uint16_t decoded_length,
                               epd_packbits_sink_t sink,
                               void *context);

#endif
