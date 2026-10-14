/*
 * Image storage and integrity helpers.
 *
 * Simulation only: the image lives in a RAM buffer (Cooja motes have plenty
 * of RAM). On real hardware replace ota_image_write()/ota_image_read() with
 * external flash / CFS accesses; the rest of the module only uses this API.
 */
#ifndef OTA_IMAGE_H_
#define OTA_IMAGE_H_

#include "ota.h"

/* Erase/prepare storage for an image of `size` bytes. */
void ota_image_prepare(uint32_t size);

/* BR: fill storage with a deterministic pseudo-random "firmware". */
void ota_image_generate(uint32_t size, uint16_t version);

void ota_image_write(uint32_t offset, const uint8_t *data, uint16_t len);
void ota_image_read(uint32_t offset, uint8_t *data, uint16_t len);

/* Number of valid bytes in page `page` / chunk `chunk` of that page. */
uint16_t ota_page_len(uint16_t page);
uint8_t ota_chunk_len(uint16_t page, uint8_t chunk);
/* Data chunks in page `page` (last page may be shorter). */
uint8_t ota_page_chunks(uint16_t page);

/* CRC16 (CCITT, lib/crc16) of a stored page. */
uint16_t ota_page_crc(uint16_t page);
/* XOR of all data chunks of a page, each zero-padded to OTA_CHUNK_SIZE. */
void ota_page_parity(uint16_t page, uint8_t *out);
/* CRC32 (IEEE 802.3) of the stored image. */
uint32_t ota_image_crc32(uint32_t size);

/* CRC16 of a message, skipping the 2-byte CRC field at crc_off. */
uint16_t ota_msg_crc(const uint8_t *buf, uint16_t len, uint16_t crc_off);

#endif /* OTA_IMAGE_H_ */
