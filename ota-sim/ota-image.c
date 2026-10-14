#include "ota-image.h"
#include "lib/crc16.h"
#include <string.h>

static uint8_t image[OTA_NUM_PAGES * OTA_PAGE_SIZE];
static uint32_t image_size;

/*---------------------------------------------------------------------------*/
void
ota_image_prepare(uint32_t size)
{
  image_size = size;
  memset(image, 0xff, sizeof(image)); /* "erased flash" */
}
/*---------------------------------------------------------------------------*/
void
ota_image_generate(uint32_t size, uint16_t version)
{
  uint32_t x = 0x9e3779b9UL ^ version;
  uint32_t i;

  ota_image_prepare(size);
  for(i = 0; i < size; i++) {
    /* xorshift32 */
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    image[i] = (uint8_t)x;
  }
}
/*---------------------------------------------------------------------------*/
void
ota_image_write(uint32_t offset, const uint8_t *data, uint16_t len)
{
  if(offset + len <= sizeof(image)) {
    memcpy(&image[offset], data, len);
  }
}
/*---------------------------------------------------------------------------*/
void
ota_image_read(uint32_t offset, uint8_t *data, uint16_t len)
{
  if(offset + len <= sizeof(image)) {
    memcpy(data, &image[offset], len);
  }
}
/*---------------------------------------------------------------------------*/
uint16_t
ota_page_len(uint16_t page)
{
  uint32_t start = (uint32_t)page * OTA_PAGE_SIZE;

  if(start >= image_size) {
    return 0;
  }
  return image_size - start < OTA_PAGE_SIZE ? image_size - start : OTA_PAGE_SIZE;
}
/*---------------------------------------------------------------------------*/
uint8_t
ota_chunk_len(uint16_t page, uint8_t chunk)
{
  uint16_t plen = ota_page_len(page);
  uint16_t start = (uint16_t)chunk * OTA_CHUNK_SIZE;

  if(chunk == OTA_CHUNKS_PER_PAGE) {
    return OTA_CHUNK_SIZE; /* parity */
  }
  if(start >= plen) {
    return 0;
  }
  return plen - start < OTA_CHUNK_SIZE ? plen - start : OTA_CHUNK_SIZE;
}
/*---------------------------------------------------------------------------*/
uint8_t
ota_page_chunks(uint16_t page)
{
  return (ota_page_len(page) + OTA_CHUNK_SIZE - 1) / OTA_CHUNK_SIZE;
}
/*---------------------------------------------------------------------------*/
uint16_t
ota_page_crc(uint16_t page)
{
  return crc16_data(&image[(uint32_t)page * OTA_PAGE_SIZE], ota_page_len(page), 0);
}
/*---------------------------------------------------------------------------*/
void
ota_page_parity(uint16_t page, uint8_t *out)
{
  uint8_t c, i, len;
  const uint8_t *p;

  memset(out, 0, OTA_CHUNK_SIZE);
  for(c = 0; c < ota_page_chunks(page); c++) {
    p = &image[(uint32_t)page * OTA_PAGE_SIZE + (uint32_t)c * OTA_CHUNK_SIZE];
    len = ota_chunk_len(page, c);
    for(i = 0; i < len; i++) {
      out[i] ^= p[i];
    }
  }
}
/*---------------------------------------------------------------------------*/
uint32_t
ota_image_crc32(uint32_t size)
{
  uint32_t crc = 0xffffffffUL;
  uint32_t i;
  uint8_t b;

  for(i = 0; i < size && i < sizeof(image); i++) {
    crc ^= image[i];
    for(b = 0; b < 8; b++) {
      crc = (crc >> 1) ^ (0xedb88320UL & (0UL - (crc & 1)));
    }
  }
  return ~crc;
}
/*---------------------------------------------------------------------------*/
uint16_t
ota_msg_crc(const uint8_t *buf, uint16_t len, uint16_t crc_off)
{
  uint16_t crc = crc16_data(buf, crc_off, 0);
  return crc16_data(buf + crc_off + 2, len - crc_off - 2, crc);
}
/*---------------------------------------------------------------------------*/
