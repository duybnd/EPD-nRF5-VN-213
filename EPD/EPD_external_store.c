#include "EPD_external_store.h"

#include <stddef.h>
#include <string.h>

#include "EPD_board.h"
#include "EPD_external_flash.h"
#include "EPD_protocol.h"

#if defined(EPD_BOARD_NRF52811_AESL)

#define EPD_STORE_SECTOR_SIZE 4096u
#define EPD_STORE_SLOT_SECTOR_COUNT 14u
#define EPD_STORE_SLOT_SIZE \
    (EPD_STORE_SLOT_SECTOR_COUNT * EPD_STORE_SECTOR_SIZE)
#define EPD_STORE_HEADER_SIZE 80u
#define EPD_STORE_MAGIC 0x53545845u
#define EPD_STORE_VERSION 1u

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t slot;
    uint32_t payload_size;
    uint32_t payload_crc;
    uint8_t format;
    uint8_t reserved[EPD_STORE_HEADER_SIZE - 25u];
    uint32_t header_crc;
} epd_store_header_t;

typedef char epd_store_header_size_must_be_80[
    (sizeof(epd_store_header_t) == EPD_STORE_HEADER_SIZE) ? 1 : -1];
typedef char epd_store_region_must_fit_slots[
    (EPD_EXTERNAL_STORE_SLOT_COUNT * EPD_STORE_SLOT_SIZE <=
     EPD_BOARD_NRF52811_AESL_IMAGE_STORE_SIZE) ? 1 : -1];

typedef struct {
    bool initialized;
    bool active;
    uint8_t slot;
    uint8_t format;
    uint32_t payload_size;
    uint32_t received;
    uint32_t crc;
} epd_store_transaction_t;

static epd_store_transaction_t s_transaction;

static uint32_t slot_address(uint8_t slot) {
    return EPD_BOARD_NRF52811_AESL_IMAGE_STORE_START +
           (uint32_t)slot * EPD_STORE_SLOT_SIZE;
}

static uint32_t store_crc32(const uint8_t *data, uint32_t length) {
    uint32_t crc = 0xFFFFFFFFu;
    crc = epd_crc32_update(crc, data, (uint16_t)length);
    return crc ^ 0xFFFFFFFFu;
}

static uint32_t header_crc(const epd_store_header_t *header) {
    return store_crc32((const uint8_t *)header,
                       offsetof(epd_store_header_t, header_crc));
}

static bool read_header(uint8_t slot, epd_store_header_t *header) {
    if (!epd_external_flash_begin()) return false;
    bool ok = epd_external_flash_read(slot_address(slot), header,
                                      sizeof(*header));
    epd_external_flash_end();
    return ok;
}

static bool erased_header(const epd_store_header_t *header) {
    const uint32_t *words = (const uint32_t *)header;
    for (uint32_t i = 0u; i < sizeof(*header) / sizeof(uint32_t); ++i)
        if (words[i] != UINT32_MAX) return false;
    return true;
}

bool epd_external_store_init(void) {
    s_transaction.initialized = epd_external_flash_begin();
    if (s_transaction.initialized) epd_external_flash_end();
    return s_transaction.initialized;
}

epd_external_store_result_t epd_external_store_begin(
    uint8_t slot, uint8_t format, uint32_t payload_size) {
    if (!s_transaction.initialized) return EPD_EXTERNAL_STORE_IO_ERROR;
    if (slot >= EPD_EXTERNAL_STORE_SLOT_COUNT ||
        payload_size == 0u ||
        payload_size > EPD_EXTERNAL_STORE_MAX_SIZE)
        return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    if (s_transaction.active) return EPD_EXTERNAL_STORE_BUSY;
    if (!epd_external_flash_begin()) return EPD_EXTERNAL_STORE_IO_ERROR;
    bool ok = true;
    for (uint8_t sector = 0u; sector < EPD_STORE_SLOT_SECTOR_COUNT; ++sector) {
        if (!epd_external_flash_erase_sector(
                slot_address(slot) + (uint32_t)sector * EPD_STORE_SECTOR_SIZE)) {
            ok = false;
            break;
        }
    }
    epd_external_flash_end();
    if (!ok) return EPD_EXTERNAL_STORE_IO_ERROR;
    memset(&s_transaction, 0, sizeof(s_transaction));
    s_transaction.initialized = true;
    s_transaction.active = true;
    s_transaction.slot = slot;
    s_transaction.format = format;
    s_transaction.payload_size = payload_size;
    s_transaction.crc = 0xFFFFFFFFu;
    return EPD_EXTERNAL_STORE_OK;
}

epd_external_store_result_t epd_external_store_append(
    const uint8_t *data, uint16_t length) {
    if (!s_transaction.active || data == NULL || length == 0u)
        return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    if ((uint32_t)length > s_transaction.payload_size -
                           s_transaction.received)
        return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    if (!epd_external_flash_begin()) return EPD_EXTERNAL_STORE_IO_ERROR;
    uint32_t address = slot_address(s_transaction.slot) +
                       EPD_STORE_HEADER_SIZE + s_transaction.received;
    bool ok = true;
    while (length != 0u) {
        uint16_t chunk = (uint16_t)(256u - (address & 255u));
        if (chunk > length) chunk = length;
        if (!epd_external_flash_program(address, data, chunk)) {
            ok = false;
            break;
        }
        s_transaction.crc = epd_crc32_update(s_transaction.crc,
                                             data, chunk);
        address += chunk;
        data += chunk;
        s_transaction.received += chunk;
        length -= chunk;
    }
    epd_external_flash_end();
    return ok ? EPD_EXTERNAL_STORE_OK : EPD_EXTERNAL_STORE_IO_ERROR;
}

epd_external_store_result_t epd_external_store_commit(void) {
    epd_store_header_t header;
    if (!s_transaction.active) return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    if (s_transaction.received != s_transaction.payload_size)
        return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    memset(&header, 0xFF, sizeof(header));
    header.magic = EPD_STORE_MAGIC;
    header.version = EPD_STORE_VERSION;
    header.slot = s_transaction.slot;
    header.payload_size = s_transaction.payload_size;
    header.payload_crc = s_transaction.crc ^ 0xFFFFFFFFu;
    header.format = s_transaction.format;
    header.header_crc = header_crc(&header);
    if (!epd_external_flash_begin()) return EPD_EXTERNAL_STORE_IO_ERROR;
    bool ok = true;
    uint32_t address = slot_address(s_transaction.slot);
    const uint8_t *data = (const uint8_t *)&header;
    uint16_t remaining = sizeof(header);
    while (remaining != 0u) {
        uint16_t chunk = remaining > 256u ? 256u : remaining;
        if (!epd_external_flash_program(address, data, chunk)) {
            ok = false;
            break;
        }
        address += chunk;
        data += chunk;
        remaining -= chunk;
    }
    epd_external_flash_end();
    s_transaction.active = false;
    return ok ? EPD_EXTERNAL_STORE_OK : EPD_EXTERNAL_STORE_IO_ERROR;
}

void epd_external_store_abort(void) {
    if (s_transaction.active) {
        uint8_t slot = s_transaction.slot;
        if (epd_external_flash_begin()) {
            for (uint8_t sector = 0u;
                 sector < EPD_STORE_SLOT_SECTOR_COUNT; ++sector)
                (void)epd_external_flash_erase_sector(
                    slot_address(slot) +
                    (uint32_t)sector * EPD_STORE_SECTOR_SIZE);
            epd_external_flash_end();
        }
    }
    s_transaction.active = false;
}

epd_external_store_result_t epd_external_store_get(
    uint8_t slot, epd_external_store_info_t *info) {
    epd_store_header_t header;
    if (slot >= EPD_EXTERNAL_STORE_SLOT_COUNT || info == NULL)
        return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    memset(info, 0, sizeof(*info));
    if (!read_header(slot, &header))
        return EPD_EXTERNAL_STORE_IO_ERROR;
    if (erased_header(&header)) return EPD_EXTERNAL_STORE_NOT_FOUND;
    if (header.magic != EPD_STORE_MAGIC ||
        header.version != EPD_STORE_VERSION ||
        header.slot != slot ||
        header.payload_size == 0u ||
        header.payload_size > EPD_EXTERNAL_STORE_MAX_SIZE ||
        header.header_crc != header_crc(&header))
        return EPD_EXTERNAL_STORE_NOT_FOUND;
    info->present = true;
    info->payload_size = header.payload_size;
    info->payload_crc = header.payload_crc;
    info->format = header.format;
    return EPD_EXTERNAL_STORE_OK;
}

epd_external_store_result_t epd_external_store_read(
    uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length) {
    epd_external_store_info_t info;
    epd_external_store_result_t result =
        epd_external_store_get(slot, &info);
    if (result != EPD_EXTERNAL_STORE_OK) return result;
    if (data == NULL || length == 0u ||
        offset > info.payload_size ||
        length > info.payload_size - offset)
        return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    if (!epd_external_flash_begin()) return EPD_EXTERNAL_STORE_IO_ERROR;
    bool ok = epd_external_flash_read(
        slot_address(slot) + EPD_STORE_HEADER_SIZE + offset,
        data, length);
    epd_external_flash_end();
    return ok ? EPD_EXTERNAL_STORE_OK : EPD_EXTERNAL_STORE_IO_ERROR;
}

epd_external_store_result_t epd_external_store_delete(uint8_t slot) {
    if (slot >= EPD_EXTERNAL_STORE_SLOT_COUNT)
        return EPD_EXTERNAL_STORE_BAD_ARGUMENT;
    if (s_transaction.active) return EPD_EXTERNAL_STORE_BUSY;
    if (!epd_external_flash_begin()) return EPD_EXTERNAL_STORE_IO_ERROR;
    bool ok = true;
    for (uint8_t sector = 0u;
         sector < EPD_STORE_SLOT_SECTOR_COUNT; ++sector) {
        if (!epd_external_flash_erase_sector(
                slot_address(slot) +
                (uint32_t)sector * EPD_STORE_SECTOR_SIZE)) {
            ok = false;
            break;
        }
    }
    epd_external_flash_end();
    return ok ? EPD_EXTERNAL_STORE_OK : EPD_EXTERNAL_STORE_IO_ERROR;
}

bool epd_external_store_busy(void) {
    return s_transaction.active;
}

#else

bool epd_external_store_init(void) { return false; }
epd_external_store_result_t epd_external_store_begin(
    uint8_t slot, uint8_t format, uint32_t payload_size) {
    (void)slot; (void)format; (void)payload_size;
    return EPD_EXTERNAL_STORE_NOT_FOUND;
}
epd_external_store_result_t epd_external_store_append(
    const uint8_t *data, uint16_t length) {
    (void)data; (void)length; return EPD_EXTERNAL_STORE_NOT_FOUND;
}
epd_external_store_result_t epd_external_store_commit(void) {
    return EPD_EXTERNAL_STORE_NOT_FOUND;
}
void epd_external_store_abort(void) {}
epd_external_store_result_t epd_external_store_get(
    uint8_t slot, epd_external_store_info_t *info) {
    (void)slot; (void)info; return EPD_EXTERNAL_STORE_NOT_FOUND;
}
epd_external_store_result_t epd_external_store_read(
    uint8_t slot, uint32_t offset, uint8_t *data, uint16_t length) {
    (void)slot; (void)offset; (void)data; (void)length;
    return EPD_EXTERNAL_STORE_NOT_FOUND;
}
epd_external_store_result_t epd_external_store_delete(uint8_t slot) {
    (void)slot; return EPD_EXTERNAL_STORE_NOT_FOUND;
}
bool epd_external_store_busy(void) { return false; }

#endif
