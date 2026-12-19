#ifndef EPD_EXTERNAL_FLASH_H
#define EPD_EXTERNAL_FLASH_H

#include <stdbool.h>
#include <stdint.h>

bool epd_external_flash_begin(void);
void epd_external_flash_end(void);
bool epd_external_flash_read(uint32_t address, void *data, uint32_t length);
bool epd_external_flash_program(uint32_t address, const void *data,
                                uint16_t length);
bool epd_external_flash_erase_sector(uint32_t address);
uint32_t epd_external_flash_last_error(void);

#endif
