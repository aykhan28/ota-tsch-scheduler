/*
 * OTA dissemination protocol: wire formats.
 *
 * All messages travel over UDP (OTA_UDP_PORT). Every message ends its fixed
 * header with a CRC16 (CCITT, lib/crc16) that covers the whole message
 * except the CRC field itself, so a corrupted frame that slipped through the
 * 802.15.4 FCS is still detected at the application layer.
 *
 * NOTE: fields are host byte order. This is fine for a homogeneous Cooja
 * simulation; switch to explicit LE/BE packing before mixing platforms.
 */
#ifndef OTA_MSG_H_
#define OTA_MSG_H_

#include <stdint.h>
#include <stddef.h>

#define OTA_MSG_ANNOUNCE   1 /* BR -> all (Trickle flood, link-local bcast) */
#define OTA_MSG_REQ        2 /* child -> preferred parent: give me page p   */
#define OTA_MSG_DATA       3 /* parent -> child: one chunk (or parity)      */
#define OTA_MSG_NOTREADY   4 /* parent -> child: I don't have page p yet    */
#define OTA_MSG_DONE       5 /* node -> BR: image received and verified     */
#define OTA_MSG_DONE_ACK   6 /* BR -> node                                  */
#define OTA_MSG_ANN_REQ    7 /* node -> neighbour: unicast me the ANNOUNCE  */
#define OTA_MSG_HAVE       8 /* v10: node -> all (Trickle, link-local bcast): pages I hold */

#define OTA_PHASE_NONE     0
#define OTA_PHASE_UPDATE   1 /* "update başlıyor" etiketi: switch to OTA mode */
#define OTA_PHASE_END      2 /* transfer finished: restore normal operation  */

/* v10: the operator's schedule mode travels in the upper 4 bits of the
 * ANNOUNCE "phase" byte, so the message size does not change. A node that
 * gets a mode it does not implement uses OTA_MODE_DEFAULT.                   */
#define OTA_ANN_PHASE_MASK 0x0f
#define OTA_ANN_MODE_SHIFT 4
#define OTA_MODE_EXTRA_COMMON 0 /* extra shared common cells during update */
#define OTA_MODE_DEDICATED    1 /* v8: per-link dedicated parent->child cells */
#define OTA_MODE_MIXED        2 /* extra common + per-link switch to dedicated */
#define OTA_MODE_DEFAULT      OTA_MODE_EXTRA_COMMON

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint8_t phase;            /* low 4 bits: phase, high 4 bits: v10 mode */
  uint16_t version;
  uint32_t image_size;
  uint32_t image_crc32;     /* end-to-end integrity of the whole image */
  uint16_t num_pages;
  uint8_t chunk_size;
  uint8_t chunks_per_page;  /* data chunks; parity chunk has this index */
  uint16_t crc;
} ota_msg_announce_t;

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint16_t version;
  uint16_t page;
  uint32_t mask;            /* bit i = chunk i wanted (bit cpp = parity) */
  uint16_t crc;
} ota_msg_req_t;

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint16_t version;
  uint16_t page;
  uint8_t chunk;            /* 0..cpp-1 data, cpp = XOR parity */
  uint8_t len;              /* valid bytes in data[] */
  uint16_t page_crc;        /* CRC16 of the complete page */
  uint16_t crc;             /* covers header (w/o crc) + data[0..len) */
  /* uint8_t data[len] follows */
} ota_msg_data_t;

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint16_t version;
  uint16_t pages_have;
  uint16_t crc;
} ota_msg_notready_t;

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint16_t version;
  uint16_t node_id;
  uint32_t image_crc32;
  uint32_t elapsed_ms;      /* ANNOUNCE reception -> image verified */
  uint16_t crc;
} ota_msg_done_t;

typedef struct __attribute__((packed)) {
  uint8_t type;
  uint16_t version;
  uint16_t node_id;
  uint16_t crc;
} ota_msg_done_ack_t;

/* Sent by a node that got a REQ/DATA for a version it has not heard
 * announced (missed every broadcast); answered with a unicast ANNOUNCE. */
typedef struct __attribute__((packed)) {
  uint8_t type;
  uint16_t version;
  uint16_t crc;
} ota_msg_ann_req_t;

/* v10 (OTA_CONF_TRICKLE_HAVE): "I hold pages 0..pages_have-1", sent with a
 * Trickle timer once a page some child was told NOTREADY for is complete. */
typedef struct __attribute__((packed)) {
  uint8_t type;
  uint16_t version;
  uint16_t pages_have;
  uint16_t crc;
} ota_msg_have_t;

#endif /* OTA_MSG_H_ */
