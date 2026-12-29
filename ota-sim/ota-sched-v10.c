/*
 * OTA-aware TSCH scheduler, v10 (plan: docs/notes/v10-plan.md).
 *
 * The operator who starts a firmware update chooses a schedule mode; the BR
 * puts it in the ANNOUNCE (upper 4 bits of the phase byte, ota-msg.h), so
 * every node learns it together with the update itself.
 *
 *   OTA_MODE_EXTRA_COMMON (0, default): Orchestra keeps its 31-slot common
 *     cell unchanged; while the update runs, each node ADDS a shared slotframe
 *     of OTA_V10_EXTRA_PERIOD (11) slots with one TX|RX|SHARED link at
 *     timeslot 0 on the common channel offset. Unicast frames that Orchestra
 *     would put on the common cell (no unicast cell to that neighbour) are
 *     bound at enqueue time to whichever of the 31 cell and the extra cell
 *     comes first from the current ASN. Broadcasts (DIO, ANNOUNCE, ...) stay
 *     on the 31 cell. No coordination at start or end. (Dec 27 "addc11" arm.)
 *   OTA_MODE_DEDICATED (1): the v8 scheduler (ota-sched-tsch.c, built here
 *     through ota-sched-v10-v8.c) on every parent->child link, no extra cells.
 *   OTA_MODE_MIXED (2): mode 0 everywhere, and a parent moves one child link
 *     to the v8 dedicated cells when that link needs many MAC transmissions:
 *     over each window of OTA_V10_WINDOW OTA DATA frames to the child, the
 *     mean number of MAC transmissions per frame is computed; above
 *     OTA_V10_UP_X100/100 the parent asks the child (LINKMODE message on the
 *     31 common cell) to listen on its dedicated cells, and once the child
 *     answers, the parent sends that child's DATA/NOTREADY frames there. The
 *     child keeps the extra common cells too, so nothing is lost while the
 *     request is on its way. By default the switch is one-way for the rest
 *     of the update (OTA_V10_SWITCH_BACK=0).
 *   Any other mode: logged, default mode used.
 *
 * Optional parts (compile-time, for the ablation):
 *   OTA_V10_CONF_RXW=1: v9a RX window on the dedicated cells (modes 1, 2).
 *   OTA_V10_CONF_EXTRA=0: mode 2 without the extra common cells.
 *   OTA_CONF_TRICKLE_HAVE=1 (ota.c): Trickle page announcement replaces
 *     NOTREADY polling (all modes).
 *
 * Retransmission counts come from link_stats_packet_sent() (wrapped by the
 * linker, see Makefile), which TSCH calls for every unicast frame with the
 * frame still in the packetbuf.
 *
 * Rule order (project-conf.h): eb_per_time_source, ota_sched_orchestra_rule
 * (v8, inactive outside modes 1/2), ota_v10_linkmode_rule (LINKMODE frames ->
 * 31 cell), unicast_per_neighbor_rpl_storing, ota_v10_rule (extra cells),
 * default_common. OTA requests go to the RPL preferred parent only.
 */
#include "contiki.h"
#include "ota.h"
#include "ota-sched.h"
#include "net/mac/tsch/tsch.h"
#include "net/packetbuf.h"
#include "net/ipv6/uip.h"
#include "net/ipv6/uip-ds6.h"
#include "net/ipv6/uip-ds6-nbr.h"
#include "net/ipv6/simple-udp.h"
#include "net/routing/rpl-classic/rpl.h"
#include "net/routing/rpl-classic/rpl-private.h"
#include "net/link-stats.h"
#include "orchestra.h"
#include "sys/ctimer.h"
#include "sys/log.h"
#include <string.h>

#define LOG_MODULE "OTA-SCHED"
#define LOG_LEVEL LOG_LEVEL_INFO

#ifdef OTA_V10_CONF_EXTRA_PERIOD
#define OTA_V10_EXTRA_PERIOD OTA_V10_CONF_EXTRA_PERIOD
#else
#define OTA_V10_EXTRA_PERIOD 11
#endif

#ifdef OTA_V10_CONF_ALT_SOURCE
#define OTA_V10_ALT_SOURCE OTA_V10_CONF_ALT_SOURCE
#else
#define OTA_V10_ALT_SOURCE 0
#endif

/* Mode 2: per-link switch (thresholds are first guesses, to be tuned). */
#ifdef OTA_V10_CONF_WINDOW
#define OTA_V10_WINDOW OTA_V10_CONF_WINDOW
#else
#define OTA_V10_WINDOW 32 /* DATA frames, about 2 pages */
#endif
#ifdef OTA_V10_CONF_UP_X100
#define OTA_V10_UP_X100 OTA_V10_CONF_UP_X100
#else
#define OTA_V10_UP_X100 150 /* switch to dedicated above 1.5 tx/frame */
#endif
#ifdef OTA_V10_CONF_SWITCH_BACK
#define OTA_V10_SWITCH_BACK OTA_V10_CONF_SWITCH_BACK
#else
#define OTA_V10_SWITCH_BACK 0
#endif
#ifdef OTA_V10_CONF_DOWN_X100
#define OTA_V10_DOWN_X100 OTA_V10_CONF_DOWN_X100
#else
#define OTA_V10_DOWN_X100 120 /* switch back below 1.2 tx/frame ... */
#endif
#ifdef OTA_V10_CONF_DOWN_WINDOWS
#define OTA_V10_DOWN_WINDOWS OTA_V10_CONF_DOWN_WINDOWS
#else
#define OTA_V10_DOWN_WINDOWS 4 /* ... in this many windows in a row */
#endif
/* Frames to the OTA port at least this long (as left in the packetbuf after
 * the frame is sent) are counted as DATA; NOTREADY is much shorter. */
#ifdef OTA_V10_CONF_DATA_MIN_LEN
#define OTA_V10_DATA_MIN_LEN OTA_V10_CONF_DATA_MIN_LEN
#else
#define OTA_V10_DATA_MIN_LEN OTA_CHUNK_SIZE
#endif

/* Back-off after a failed switch request (separate arm, off by default): after
 * the parent gives up on a LINKMODE request to dedicated cells, it skips this
 * many over-threshold windows of that link before asking again. 0 = ask again
 * at the next window (the behaviour of the ablation runs). */
#ifdef OTA_V10_CONF_LM_BACKOFF
#define OTA_V10_LM_BACKOFF OTA_V10_CONF_LM_BACKOFF
#else
#define OTA_V10_LM_BACKOFF 0
#endif

/* Ablation: OTA_V10_CONF_EXTRA=0 leaves out the extra common cells in
 * mode 2 (only the per-link switch remains). */
#ifdef OTA_V10_CONF_EXTRA
#define OTA_V10_EXTRA OTA_V10_CONF_EXTRA
#else
#define OTA_V10_EXTRA 1
#endif

/* Part "RX window" (v9a): dedicated RX cells only while a request is open. */
#ifdef OTA_V10_CONF_RXW
#define OTA_V10_RXW OTA_V10_CONF_RXW
#else
#define OTA_V10_RXW 0
#endif

#ifndef OTA_V10_LM_DEBUG
#define OTA_V10_LM_DEBUG 0
#endif
#define OTA_V10_LM_PORT       (OTA_UDP_PORT + 1)
#define OTA_V10_LM_RETRY      (CLOCK_SECOND * 8)
#define OTA_V10_LM_MAX_TRIES  5
#define OTA_V10_MAX_LINKS     16
#define OTA_V10_NONE          0xffff

#define LM_REQ  1
#define LM_ACK  2
#define LM_NACK 3 /* sender is not my preferred parent (any more) */
typedef struct __attribute__((packed)) {
  uint8_t type;
  uint8_t dedicated;
  uint16_t version;
} lm_msg_t;

/* Parent side, per child link */
#define LINK_SHARED    0
#define LINK_REQUESTED 1
#define LINK_DEDICATED 2
struct v10_link {
  linkaddr_t addr;
  uint16_t sum_tx;
  uint8_t n;
  uint8_t state;
  uint8_t want; /* requested state (dedicated 1 / shared 0) while REQUESTED */
  uint8_t tries;
  uint8_t calm_windows;
  uint8_t used;
#if OTA_V10_LM_BACKOFF
  uint8_t hold; /* over-threshold windows still to skip after a give-up */
#endif
};

void ota_v8_update_begin(const ota_info_t *info);
void ota_v8_update_end(const ota_info_t *info, uint8_t image_ok);
uint8_t ota_v8_alt_source_allowed(void);
void ota_v8_refresh(void);
void ota_v8_rx_window(uint8_t on);
void __real_link_stats_packet_sent(const linkaddr_t *lladdr, int status, int numtx);
void __wrap_link_stats_packet_sent(const linkaddr_t *lladdr, int status, int numtx);

static uint16_t own_handle, common_handle;
static struct tsch_slotframe *extra_sf;
static uint8_t active_mode;
static uint8_t update_on;
static uint16_t cur_version;
static uint32_t n_extra, n_common;

static struct v10_link links[OTA_V10_MAX_LINKS];
static uint16_t ded_parent = OTA_V10_NONE; /* child side */
static struct simple_udp_connection lm_conn;
static uint8_t lm_registered;
static struct ctimer lm_timer;
static uint16_t n_switch_up, n_switch_down, n_lm_fail;

/*---------------------------------------------------------------------------*/
static uint16_t
node_id_of(const linkaddr_t *addr)
{
  return ((uint16_t)addr->u8[LINKADDR_SIZE - 2] << 8) | addr->u8[LINKADDR_SIZE - 1];
}
/*---------------------------------------------------------------------------*/
static const linkaddr_t *
preferred_parent_lladdr(void)
{
  rpl_dag_t *dag = rpl_get_any_dag();
  if(dag == NULL || dag->preferred_parent == NULL) {
    return NULL;
  }
  return rpl_get_parent_lladdr(dag->preferred_parent);
}
/*---------------------------------------------------------------------------*/
static struct v10_link *
link_find(const linkaddr_t *addr, uint8_t create)
{
  uint8_t i;
  struct v10_link *free_l = NULL;
  for(i = 0; i < OTA_V10_MAX_LINKS; i++) {
    if(links[i].used && linkaddr_cmp(&links[i].addr, addr)) {
      return &links[i];
    }
    if(!links[i].used && free_l == NULL) {
      free_l = &links[i];
    }
  }
  if(create && free_l != NULL) {
    memset(free_l, 0, sizeof(*free_l));
    linkaddr_copy(&free_l->addr, addr);
    free_l->used = 1;
    return free_l;
  }
  return NULL;
}
/*---------------------------------------------------------------------------*/
/* Mode 0: extra common cells                                                */
/*---------------------------------------------------------------------------*/
static void
extra_common_add(void)
{
  if(extra_sf != NULL) {
    return;
  }
  extra_sf = tsch_schedule_add_slotframe(own_handle, OTA_V10_EXTRA_PERIOD);
  if(extra_sf == NULL) {
    LOG_WARN("v10: could not add the extra slotframe\n");
    return;
  }
  tsch_schedule_add_link(extra_sf, LINK_OPTION_RX | LINK_OPTION_TX | LINK_OPTION_SHARED,
                         LINK_TYPE_NORMAL, &tsch_broadcast_address,
                         0, ORCHESTRA_DEFAULT_COMMON_CHANNEL_OFFSET, 1);
  LOG_INFO("v10: extra common slotframe %u (len %u) added\n", own_handle, OTA_V10_EXTRA_PERIOD);
}
/*---------------------------------------------------------------------------*/
static void
extra_common_remove(void)
{
  if(extra_sf != NULL) {
    /* packets still bound to the removed slotframe are dropped by tsch-stale-watchdog.c */
    tsch_schedule_remove_slotframe(extra_sf);
    extra_sf = NULL;
    LOG_INFO("v10: extra common slotframe removed\n");
  }
}
/*---------------------------------------------------------------------------*/
/* Mode 2: LINKMODE messages (parent <-> child, 31 common cell)              */
/*---------------------------------------------------------------------------*/
static void
lm_send(const linkaddr_t *to, uint8_t type, uint8_t dedicated)
{
  uip_ipaddr_t ip;
  lm_msg_t m;
  m.type = type;
  m.dedicated = dedicated;
  m.version = cur_version;
  uip_create_linklocal_prefix(&ip);
  uip_ds6_set_addr_iid(&ip, (uip_lladdr_t *)to);
  simple_udp_sendto(&lm_conn, &m, sizeof(m), &ip);
}
/*---------------------------------------------------------------------------*/
static void
lm_retry(void *ptr)
{
  uint8_t i, pending = 0;
  if(!update_on) {
    return;
  }
  for(i = 0; i < OTA_V10_MAX_LINKS; i++) {
    struct v10_link *l = &links[i];
    if(!l->used || l->state != LINK_REQUESTED) {
      continue;
    }
    if(l->tries >= OTA_V10_LM_MAX_TRIES) {
      /* no answer: stay as we were (the child keeps the extra cells) */
      l->state = l->want ? LINK_SHARED : LINK_DEDICATED;
      n_lm_fail++;
#if OTA_V10_LM_BACKOFF
      if(l->want) {
        l->hold = OTA_V10_LM_BACKOFF;
      }
#endif
      LOG_WARN("v10: child %u did not answer LINKMODE(%u), giving up\n",
               node_id_of(&l->addr), l->want);
      if(!l->want) {
        ota_v8_refresh();
      }
      continue;
    }
    l->tries++;
    lm_send(&l->addr, LM_REQ, l->want);
    pending = 1;
  }
  if(pending) {
    ctimer_set(&lm_timer, OTA_V10_LM_RETRY, lm_retry, NULL);
  }
}
/*---------------------------------------------------------------------------*/
static void
lm_request(struct v10_link *l, uint8_t dedicated)
{
  l->want = dedicated;
  l->state = LINK_REQUESTED;
  l->tries = 1;
  if(!dedicated) {
    /* switching back: stop using the dedicated cells at once; the child
     * still listens on the extra common cells */
    ota_v8_refresh();
  }
  lm_send(&l->addr, LM_REQ, dedicated);
  ctimer_set(&lm_timer, OTA_V10_LM_RETRY, lm_retry, NULL);
}
/*---------------------------------------------------------------------------*/
static void
lm_rx(struct simple_udp_connection *c, const uip_ipaddr_t *sender_addr,
      uint16_t sender_port, const uip_ipaddr_t *receiver_addr,
      uint16_t receiver_port, const uint8_t *data, uint16_t datalen)
{
  lm_msg_t m;
  const uip_lladdr_t *ll;
  const linkaddr_t *parent;
  if(datalen != sizeof(m) || !update_on || active_mode != OTA_MODE_MIXED) {
    return;
  }
  memcpy(&m, data, sizeof(m));
  if(m.version != cur_version) {
    return;
  }
  ll = uip_ds6_nbr_lladdr_from_ipaddr(sender_addr);
  if(ll == NULL) {
    return;
  }
  if(m.type == LM_REQ) {
    parent = preferred_parent_lladdr();
    if(parent == NULL || !linkaddr_cmp(parent, (const linkaddr_t *)ll)) {
      LOG_INFO("v10: LINKMODE(%u) from %u, not my parent, refused\n", m.dedicated,
               node_id_of((const linkaddr_t *)ll));
      lm_send((const linkaddr_t *)ll, LM_NACK, m.dedicated);
      return;
    }
    ded_parent = m.dedicated ? node_id_of((const linkaddr_t *)ll) : OTA_V10_NONE;
    LOG_INFO("v10: parent %u asks for %s cells\n", node_id_of((const linkaddr_t *)ll),
             m.dedicated ? "dedicated" : "shared");
    ota_v8_refresh();
    lm_send((const linkaddr_t *)ll, LM_ACK, m.dedicated);
  } else if(m.type == LM_NACK) {
    struct v10_link *l = link_find((const linkaddr_t *)ll, 0);
    if(l == NULL || l->state != LINK_REQUESTED) {
      return;
    }
    /* the neighbour has another parent now: forget the link */
    LOG_INFO("v10: %u is not my child any more, link dropped\n", node_id_of(&l->addr));
    memset(l, 0, sizeof(*l));
    ota_v8_refresh();
  } else if(m.type == LM_ACK) {
    struct v10_link *l = link_find((const linkaddr_t *)ll, 0);
    if(l == NULL || l->state != LINK_REQUESTED || l->want != m.dedicated) {
      return;
    }
    l->state = m.dedicated ? LINK_DEDICATED : LINK_SHARED;
    l->sum_tx = 0;
    l->n = 0;
    l->calm_windows = 0;
    if(m.dedicated) {
      n_switch_up++;
    } else {
      n_switch_down++;
    }
    LOG_INFO("v10: link to child %u now %s\n", node_id_of(&l->addr),
             m.dedicated ? "dedicated" : "shared");
    ota_v8_refresh();
  }
}
/*---------------------------------------------------------------------------*/
/* Retransmission counter (linker-wrapped link_stats_packet_sent)            */
/*---------------------------------------------------------------------------*/
static void
count_tx(const linkaddr_t *dest, int status, int numtx)
{
  struct v10_link *l;
  uint16_t avg_x100;

  if(!update_on || active_mode != OTA_MODE_MIXED || dest == NULL ||
     linkaddr_cmp(dest, &linkaddr_null)) {
    return;
  }
  if(status != MAC_TX_OK && status != MAC_TX_NOACK) {
    return;
  }
  if(packetbuf_attr(PACKETBUF_ATTR_NETWORK_ID) != UIP_PROTO_UDP ||
     packetbuf_attr(PACKETBUF_ATTR_CHANNEL) != UIP_HTONS(OTA_UDP_PORT) ||
     packetbuf_datalen() < OTA_V10_DATA_MIN_LEN) {
    return;
  }
  l = link_find(dest, 1);
  if(l == NULL) {
    return;
  }
  l->sum_tx += (uint16_t)numtx;
  l->n++;
  if(l->n < OTA_V10_WINDOW) {
    return;
  }
  avg_x100 = (uint16_t)((uint32_t)l->sum_tx * 100 / l->n);
  l->sum_tx = 0;
  l->n = 0;
#if OTA_V10_LM_BACKOFF
  if(l->state == LINK_SHARED && avg_x100 > OTA_V10_UP_X100 && l->hold > 0) {
    l->hold--;
    LOG_INFO("v10: child %u over threshold, %u windows of back-off left\n",
             node_id_of(dest), l->hold);
  } else
#endif
  if(l->state == LINK_SHARED && avg_x100 > OTA_V10_UP_X100) {
    LOG_INFO("v10: child %u avg tx %u.%02u over %u frames on shared cells -> ask for dedicated\n",
             node_id_of(dest), avg_x100 / 100, avg_x100 % 100, OTA_V10_WINDOW);
    lm_request(l, 1);
  } else if(OTA_V10_SWITCH_BACK && l->state == LINK_DEDICATED) {
    l->calm_windows = avg_x100 < OTA_V10_DOWN_X100 ? l->calm_windows + 1 : 0;
    if(l->calm_windows >= OTA_V10_DOWN_WINDOWS) {
      LOG_INFO("v10: child %u avg tx below %u.%02u for %u windows -> back to shared\n",
               node_id_of(dest), OTA_V10_DOWN_X100 / 100, OTA_V10_DOWN_X100 % 100,
               OTA_V10_DOWN_WINDOWS);
      lm_request(l, 0);
    }
  }
}
/*---------------------------------------------------------------------------*/
/* LINKMODE frames are kept out of the link statistics: they travel on the
 * busy shared 31 cell, and a lost one (8 transmissions, no ACK) adds the
 * no-ACK penalty to the ETX of the parent-child link, which raised the
 * child's rank and, without the extra cells, made the RPL tree fall apart
 * (lossy channel 0.8, seed 4, 28 Dec). */
void
__wrap_link_stats_packet_sent(const linkaddr_t *lladdr, int status, int numtx)
{
  if(packetbuf_attr(PACKETBUF_ATTR_NETWORK_ID) == UIP_PROTO_UDP &&
     packetbuf_attr(PACKETBUF_ATTR_CHANNEL) == UIP_HTONS(OTA_V10_LM_PORT)) {
#if OTA_V10_LM_DEBUG
    LOG_INFO("v10: LINKMODE frame to %u: status %d numtx %d\n",
             lladdr != NULL ? node_id_of(lladdr) : 0, status, numtx);
#endif
    return;
  }
  count_tx(lladdr, status, numtx);
  __real_link_stats_packet_sent(lladdr, status, numtx);
}
/*---------------------------------------------------------------------------*/
/* Hooks asked by the v8 part (ota-sched-tsch.c, OTA_V8_HOOKS)               */
/*---------------------------------------------------------------------------*/
uint8_t
ota_v8_rx_allowed(uint16_t parent_id)
{
  if(active_mode == OTA_MODE_DEDICATED) {
    return 1;
  }
  return active_mode == OTA_MODE_MIXED && parent_id == ded_parent;
}
/*---------------------------------------------------------------------------*/
uint8_t
ota_v8_tx_allowed(void)
{
  uint8_t i;
  if(active_mode == OTA_MODE_DEDICATED) {
    return 1;
  }
  if(active_mode != OTA_MODE_MIXED) {
    return 0;
  }
  for(i = 0; i < OTA_V10_MAX_LINKS; i++) {
    if(links[i].used && links[i].state == LINK_DEDICATED) {
      return 1;
    }
  }
  return 0;
}
/*---------------------------------------------------------------------------*/
uint8_t
ota_v8_child_allowed(const linkaddr_t *child)
{
  struct v10_link *l;
  if(active_mode == OTA_MODE_DEDICATED) {
    return 1;
  }
  if(active_mode != OTA_MODE_MIXED) {
    return 0;
  }
  l = link_find(child, 0);
  return l != NULL && l->state == LINK_DEDICATED;
}
uint8_t
ota_v8_rxw_gate(void)
{
  return OTA_V10_RXW;
}
/*---------------------------------------------------------------------------*/
void
ota_sched_rx_window(uint8_t on)
{
  if(OTA_V10_RXW && update_on && active_mode != OTA_MODE_EXTRA_COMMON) {
    ota_v8_rx_window(on);
  }
}
/*---------------------------------------------------------------------------*/
/* Orchestra rules                                                           */
/*---------------------------------------------------------------------------*/
static void
init(uint16_t sf_handle)
{
  own_handle = sf_handle;
  common_handle = sf_handle + 1; /* default_common is the next rule */
}
/*---------------------------------------------------------------------------*/
static int
select_packet(uint16_t *slotframe, uint16_t *timeslot, uint16_t *channel_offset)
{
  uint32_t asn, d_common, d_extra;
  if(extra_sf == NULL) {
    return 0;
  }
  if(packetbuf_attr(PACKETBUF_ATTR_FRAME_TYPE) != FRAME802154_DATAFRAME) {
    return 0;
  }
  if(linkaddr_cmp(packetbuf_addr(PACKETBUF_ADDR_RECEIVER), &linkaddr_null)) {
    return 0; /* broadcast: stays on the 31 cell (default_common) */
  }
  asn = tsch_current_asn.ls4b;
  d_common = (ORCHESTRA_COMMON_SHARED_PERIOD - asn % ORCHESTRA_COMMON_SHARED_PERIOD) % ORCHESTRA_COMMON_SHARED_PERIOD;
  d_extra = (OTA_V10_EXTRA_PERIOD - asn % OTA_V10_EXTRA_PERIOD) % OTA_V10_EXTRA_PERIOD;
  if(slotframe != NULL) {
    *slotframe = d_extra < d_common ? own_handle : common_handle;
  }
  if(timeslot != NULL) {
    *timeslot = 0;
  }
  if(d_extra < d_common) {
    n_extra++;
  } else {
    n_common++;
  }
  return 1;
}
/*---------------------------------------------------------------------------*/
struct orchestra_rule ota_v10_rule = {
  init, NULL, select_packet, NULL, NULL, NULL, NULL, "ota v10", OTA_V10_EXTRA_PERIOD,
};
/*---------------------------------------------------------------------------*/
/* LINKMODE frames always go on the 31 common cell, which parent and child
 * both keep in every mode. This rule precedes the unicast rule. */
static int
lm_select_packet(uint16_t *slotframe, uint16_t *timeslot, uint16_t *channel_offset)
{
  if(packetbuf_attr(PACKETBUF_ATTR_FRAME_TYPE) != FRAME802154_DATAFRAME ||
     packetbuf_attr(PACKETBUF_ATTR_NETWORK_ID) != UIP_PROTO_UDP ||
     packetbuf_attr(PACKETBUF_ATTR_CHANNEL) != UIP_HTONS(OTA_V10_LM_PORT) ||
     linkaddr_cmp(packetbuf_addr(PACKETBUF_ADDR_RECEIVER), &linkaddr_null)) {
    return 0;
  }
  if(slotframe != NULL) {
    *slotframe = common_handle;
  }
  if(timeslot != NULL) {
    *timeslot = 0;
  }
  return 1;
}
/*---------------------------------------------------------------------------*/
struct orchestra_rule ota_v10_linkmode_rule = {
  NULL, NULL, lm_select_packet, NULL, NULL, NULL, NULL, "ota v10 linkmode", 0,
};
/*---------------------------------------------------------------------------*/
/* Hooks called by ota.c                                                     */
/*---------------------------------------------------------------------------*/
void
ota_sched_update_begin(const ota_info_t *info)
{
  active_mode = info->mode;
  if(active_mode > OTA_MODE_MIXED) {
    LOG_WARN("v10: unknown mode %u, using default mode %u\n", info->mode, OTA_MODE_DEFAULT);
    active_mode = OTA_MODE_DEFAULT;
  }
  LOG_INFO("enter update mode (v%u, %u pages) - v10 mode %u (announced %u)\n",
           info->version, info->num_pages, active_mode, info->mode);
  update_on = 1;
  cur_version = info->version;
  memset(links, 0, sizeof(links));
  ded_parent = OTA_V10_NONE;
  n_switch_up = n_switch_down = n_lm_fail = 0;
  if(!lm_registered) {
    simple_udp_register(&lm_conn, OTA_V10_LM_PORT, NULL, OTA_V10_LM_PORT, lm_rx);
    lm_registered = 1;
  }
  if(active_mode != OTA_MODE_DEDICATED &&
     (OTA_V10_EXTRA || active_mode == OTA_MODE_EXTRA_COMMON)) {
    extra_common_add();
  }
  if(active_mode != OTA_MODE_EXTRA_COMMON) {
    ota_v8_update_begin(info);
  }
}
/*---------------------------------------------------------------------------*/
void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  uint8_t i, ded = 0;
  for(i = 0; i < OTA_V10_MAX_LINKS; i++) {
    ded += links[i].used && links[i].state == LINK_DEDICATED;
  }
  LOG_INFO("leave update mode (v%u, image %s) - v10 mode %u (unicast on extra %lu, on common %lu; switches up %u down %u failed %u, dedicated now %u, rx from parent %u)\n",
           info->version, image_ok ? "ok" : "MISSING", active_mode,
           (unsigned long)n_extra, (unsigned long)n_common,
           n_switch_up, n_switch_down, n_lm_fail, ded,
           ded_parent == OTA_V10_NONE ? 0 : ded_parent);
  update_on = 0;
  ctimer_stop(&lm_timer);
  extra_common_remove();
  if(active_mode != OTA_MODE_EXTRA_COMMON) {
    ota_v8_update_end(info, image_ok);
  }
  memset(links, 0, sizeof(links));
  ded_parent = OTA_V10_NONE;
}
/*---------------------------------------------------------------------------*/
uint8_t
ota_sched_alt_source_allowed(void)
{
  if(active_mode == OTA_MODE_DEDICATED) {
    return ota_v8_alt_source_allowed();
  }
  return OTA_V10_ALT_SOURCE;
}
/*---------------------------------------------------------------------------*/
