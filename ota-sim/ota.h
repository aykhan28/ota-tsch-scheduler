/*
 * OTA firmware dissemination (simulation, phase 1).
 *
 *  1. BR (RPL root) floods an ANNOUNCE(phase=UPDATE) with Trickle.
 *     Every node that hears it prepares storage and calls
 *     ota_sched_update_begin() so the TSCH scheduler can switch to its
 *     firmware-update schedule.
 *  2. Each node pulls the image page by page from its RPL preferred parent
 *     (receiver-driven, pipelined, Deluge/MNP-like store-and-forward). A node
 *     serves a page to its children as soon as it has verified that page.
 *  3. When the image CRC32 matches, the node reports DONE to the BR.
 *  4. When all expected nodes are done (or a global timeout expires), the BR
 *     floods ANNOUNCE(phase=END); nodes call ota_sched_update_end() and go
 *     back to the normal configuration.
 *
 * Integrity layers:
 *  - CRC16 per message (detects corrupted chunks -> dropped, re-requested)
 *  - XOR parity chunk per page (rebuilds one lost chunk w/o a round trip)
 *  - CRC16 per page (page assembly check)
 *  - CRC32 over the whole image (end-to-end, from the BR's announcement)
 */
#ifndef OTA_H_
#define OTA_H_

#include "contiki.h"
#include "ota-msg.h"

/*---------------------------------------------------------------------------*/
/* Configuration (override in project-conf.h or with -D on the command line) */

#ifdef OTA_CONF_IMAGE_SIZE
#define OTA_IMAGE_SIZE OTA_CONF_IMAGE_SIZE
#else
#define OTA_IMAGE_SIZE (180UL * 1024UL)
#endif

/* 64 B payload + 11 B header fits one 802.15.4 frame with link-local
 * IPHC/UDP compression -> no 6LoWPAN fragmentation. */
#ifdef OTA_CONF_CHUNK_SIZE
#define OTA_CHUNK_SIZE OTA_CONF_CHUNK_SIZE
#else
#define OTA_CHUNK_SIZE 64
#endif

/* Data chunks per page (max 31, parity uses index CHUNKS_PER_PAGE). */
#ifdef OTA_CONF_CHUNKS_PER_PAGE
#define OTA_CHUNKS_PER_PAGE OTA_CONF_CHUNKS_PER_PAGE
#else
#define OTA_CHUNKS_PER_PAGE 16
#endif

/* Send one XOR parity chunk per page (FEC: rebuilds a single lost chunk
 * without a request round trip, costs 1/CHUNKS_PER_PAGE extra airtime). */
#ifdef OTA_CONF_USE_PARITY
#define OTA_USE_PARITY OTA_CONF_USE_PARITY
#else
#define OTA_USE_PARITY 1
#endif

#define OTA_PAGE_SIZE ((uint32_t)OTA_CHUNK_SIZE * OTA_CHUNKS_PER_PAGE)
#define OTA_NUM_PAGES ((OTA_IMAGE_SIZE + OTA_PAGE_SIZE - 1) / OTA_PAGE_SIZE)

#ifdef OTA_CONF_UDP_PORT
#define OTA_UDP_PORT OTA_CONF_UDP_PORT
#else
#define OTA_UDP_PORT 7700
#endif

/* Number of non-root nodes the BR waits for before sending END. */
#ifdef OTA_CONF_EXPECTED_NODES
#define OTA_EXPECTED_NODES OTA_CONF_EXPECTED_NODES
#else
#define OTA_EXPECTED_NODES 49
#endif

/* Highest node_id tracked by the BR (bitmap size). */
#ifdef OTA_CONF_MAX_NODE_ID
#define OTA_MAX_NODE_ID OTA_CONF_MAX_NODE_ID
#else
#define OTA_MAX_NODE_ID 256
#endif

/* BR: time after boot before the "new firmware" arrives (0 = only by the
 * serial command "ota start"). */
#ifdef OTA_CONF_START_DELAY
#define OTA_START_DELAY OTA_CONF_START_DELAY
#else
#define OTA_START_DELAY (CLOCK_SECOND * 300)
#endif

/* BR: give up waiting for DONE reports after this long and send END anyway. */
#ifdef OTA_CONF_GLOBAL_TIMEOUT
#define OTA_GLOBAL_TIMEOUT OTA_CONF_GLOBAL_TIMEOUT
#else
#define OTA_GLOBAL_TIMEOUT (CLOCK_SECOND * 60UL * 360UL)
#endif

/* Trickle for ANNOUNCE (RFC 6206): Imin, number of doublings, redundancy k */
#ifdef OTA_CONF_TRICKLE_IMIN
#define OTA_TRICKLE_IMIN OTA_CONF_TRICKLE_IMIN
#else
#define OTA_TRICKLE_IMIN (CLOCK_SECOND * 2)
#endif
#ifdef OTA_CONF_TRICKLE_IMAX
#define OTA_TRICKLE_IMAX OTA_CONF_TRICKLE_IMAX
#else
#define OTA_TRICKLE_IMAX 7 /* 2 s * 2^7 = 256 s */
#endif
#ifdef OTA_CONF_TRICKLE_K
#define OTA_TRICKLE_K OTA_CONF_TRICKLE_K
#else
#define OTA_TRICKLE_K 2
#endif

/* Receiver: re-request if no chunk arrives for this long. */
#ifdef OTA_CONF_REQ_TIMEOUT
#define OTA_REQ_TIMEOUT OTA_CONF_REQ_TIMEOUT
#else
#define OTA_REQ_TIMEOUT (CLOCK_SECOND * 6)
#endif

/* Receiver: wait this long after NOTREADY before asking again. */
#ifdef OTA_CONF_NOTREADY_BACKOFF
#define OTA_NOTREADY_BACKOFF OTA_CONF_NOTREADY_BACKOFF
#else
#define OTA_NOTREADY_BACKOFF (CLOCK_SECOND * 5)
#endif

/* Receiver: rounds (NOTREADY or timeout) without progress before trying
 * another neighbour as source, and pages taken from such an alternative
 * source before returning to the RPL parent. */
#ifdef OTA_CONF_STALL_LIMIT
#define OTA_STALL_LIMIT OTA_CONF_STALL_LIMIT
#else
#define OTA_STALL_LIMIT 6
#endif
#ifdef OTA_CONF_ALT_PAGES
#define OTA_ALT_PAGES OTA_CONF_ALT_PAGES
#else
#define OTA_ALT_PAGES 10
#endif

/* Sender: minimum spacing between two chunks handed to the MAC. */
#ifdef OTA_CONF_TX_INTERVAL
#define OTA_TX_INTERVAL OTA_CONF_TX_INTERVAL
#else
#define OTA_TX_INTERVAL (CLOCK_SECOND / 100)
#endif

/* Sender: keep this many queuebufs free for RPL/EB/other traffic. */
#ifdef OTA_CONF_QUEUEBUF_RESERVE
#define OTA_QUEUEBUF_RESERVE OTA_CONF_QUEUEBUF_RESERVE
#else
#define OTA_QUEUEBUF_RESERVE 4
#endif

/* Sender: max OTA frames queued in the MAC for one child (TSCH only).
 * 1 is enough (one cell per slotframe) and keeps queues free for control
 * traffic; larger windows made RPL/TSCH collapse in the 50-node scenario. */
#ifdef OTA_CONF_NBR_WINDOW
#define OTA_NBR_WINDOW OTA_CONF_NBR_WINDOW
#else
#define OTA_NBR_WINDOW 1
#endif

/* Sender: hold back OTA frames while traffic towards the parent / TSCH time
 * source (keep-alive, DAO, REQ, DONE) is queued, for at most
 * OTA_MAC_IDLE_MAX_WAIT (TSCH only). */
#ifdef OTA_CONF_MAC_IDLE_ONLY
#define OTA_MAC_IDLE_ONLY OTA_CONF_MAC_IDLE_ONLY
#else
#define OTA_MAC_IDLE_ONLY 1
#endif
#ifdef OTA_CONF_MAC_IDLE_MAX_WAIT
#define OTA_MAC_IDLE_MAX_WAIT OTA_CONF_MAC_IDLE_MAX_WAIT
#else
#define OTA_MAC_IDLE_MAX_WAIT (CLOCK_SECOND * 3)
#endif

/* Receiver: period of the STATUS log line while an update is running. */
/* Period of the NET log line (rank, parent, neighbours, routes) from boot,
 * used by ota-viz (0 = off). */
#ifdef OTA_CONF_NET_STATUS_PERIOD
#define OTA_NET_STATUS_PERIOD OTA_CONF_NET_STATUS_PERIOD
#else
#define OTA_NET_STATUS_PERIOD (CLOCK_SECOND * 30)
#endif

/* Log the sender job list with the STATUS line (debug). */
#ifdef OTA_CONF_DEBUG_JOBS
#define OTA_DEBUG_JOBS OTA_CONF_DEBUG_JOBS
#else
#define OTA_DEBUG_JOBS 0
#endif

#ifdef OTA_CONF_STATUS_PERIOD
#define OTA_STATUS_PERIOD OTA_CONF_STATUS_PERIOD
#else
#define OTA_STATUS_PERIOD (CLOCK_SECOND * 60)
#endif

/* Sender: concurrent child requests served (round-robin). */
#ifdef OTA_CONF_MAX_JOBS
#define OTA_MAX_JOBS OTA_CONF_MAX_JOBS
#else
#define OTA_MAX_JOBS 8
#endif

/* DONE retransmission period (until DONE_ACK or END). */
#ifdef OTA_CONF_DONE_RETRY
#define OTA_DONE_RETRY OTA_CONF_DONE_RETRY
#else
#define OTA_DONE_RETRY (CLOCK_SECOND * 20)
#endif

/* v10 part "Trickle page announcement": a node that answered NOTREADY
 * announces with Trickle when it holds the waited-for page, and a child that
 * got NOTREADY waits for that announcement from its source (with a longer
 * fallback time-out) instead of polling every OTA_NOTREADY_BACKOFF. 0 = off
 * (original protocol). */
#ifdef OTA_CONF_TRICKLE_HAVE
#define OTA_TRICKLE_HAVE OTA_CONF_TRICKLE_HAVE
#else
#define OTA_TRICKLE_HAVE 0
#endif
#ifdef OTA_CONF_HAVE_IMIN
#define OTA_HAVE_IMIN OTA_CONF_HAVE_IMIN
#else
#define OTA_HAVE_IMIN (CLOCK_SECOND / 2)
#endif
#ifdef OTA_CONF_HAVE_IMAX
#define OTA_HAVE_IMAX OTA_CONF_HAVE_IMAX
#else
#define OTA_HAVE_IMAX 5 /* 0.5 s * 2^5 = 16 s */
#endif
#ifdef OTA_CONF_HAVE_K
#define OTA_HAVE_K OTA_CONF_HAVE_K
#else
#define OTA_HAVE_K 1
#endif
/* At most this many HAVEs per new page; the timer keeps running silently. */
#ifdef OTA_CONF_HAVE_MAX_TX
#define OTA_HAVE_MAX_TX OTA_CONF_HAVE_MAX_TX
#else
#define OTA_HAVE_MAX_TX 3
#endif
#ifdef OTA_CONF_HAVE_FALLBACK
#define OTA_HAVE_FALLBACK OTA_CONF_HAVE_FALLBACK
#else
#define OTA_HAVE_FALLBACK (CLOCK_SECOND * 20)
#endif

/* v10: schedule mode the BR (operator) puts in its ANNOUNCE (OTA_MODE_*). */
#ifdef OTA_CONF_ROOT_MODE
#define OTA_ROOT_MODE OTA_CONF_ROOT_MODE
#else
#define OTA_ROOT_MODE OTA_MODE_DEFAULT
#endif

/* Fault injection: flip one random bit in N out of 10000 received DATA
 * messages to exercise the CRC/retransmission path (0 = off). */
#ifdef OTA_CONF_BITERR_PER_10K
#define OTA_BITERR_PER_10K OTA_CONF_BITERR_PER_10K
#else
#define OTA_BITERR_PER_10K 0
#endif

/*---------------------------------------------------------------------------*/
typedef struct {
  uint8_t phase;
  uint16_t version;
  uint32_t image_size;
  uint32_t image_crc32;
  uint16_t num_pages;
  uint8_t chunk_size;
  uint8_t chunks_per_page;
  uint8_t mode;              /* v10 schedule mode chosen by the operator */
} ota_info_t;

typedef struct {
  uint32_t chunks_rx;
  uint32_t chunks_dup;
  uint32_t chunks_stale;
  uint32_t chunk_crc_err;
  uint32_t chunks_tx;
  uint32_t tx_backoffs;
  uint16_t parity_recovered;
  uint16_t page_crc_err;
  uint16_t image_crc_err;
  uint32_t reqs_tx;
  uint32_t reqs_rx;
  uint16_t timeouts;
  uint16_t notready_rx;
  uint16_t src_switches;
  uint16_t jobs_dropped;
} ota_stats_t;

/* Start the OTA service. is_root != 0 -> this node is the border router. */
void ota_init(uint8_t is_root);

/* BR only: a new firmware image "arrived", start disseminating it. */
int ota_root_start_update(void);

/* Current announcement known to this node (phase OTA_PHASE_NONE if none). */
const ota_info_t *ota_get_info(void);

/* 1 while between UPDATE and END (i.e. the OTA schedule should be active). */
uint8_t ota_is_update_active(void);

/* Pages received and verified so far (== num_pages when complete). */
uint16_t ota_pages_complete(void);

const ota_stats_t *ota_get_stats(void);

#endif /* OTA_H_ */
