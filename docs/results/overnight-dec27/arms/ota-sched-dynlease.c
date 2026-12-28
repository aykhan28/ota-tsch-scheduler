/*
 * Diagnostic baseline arm (not part of the repository): Orchestra with the
 * common shared slotframe shortened from ORCHESTRA_COMMON_SHARED_PERIOD (31)
 * to DYN_COMMON_UPDATE_PERIOD (11) only while an OTA update is active.
 * Uses the same per-node trigger as the OTA-aware scheduler (v8):
 * ota_sched_update_begin() runs in enter_update() when the node learns of the
 * update, ota_sched_update_end() in leave_update() when the END arrives.
 */
#include "contiki.h"
#include "ota-sched.h"
#include "ota.h"
#include "net/ipv6/uip-ds6-route.h"
#ifndef DYN_LEASE_FORMULA
#define DYN_LEASE_FORMULA 0
#endif
#include "net/mac/tsch/tsch.h"
#include "orchestra.h"
#include "sys/log.h"
#include <string.h>

#define LOG_MODULE "OTA-SCHED"
#define LOG_LEVEL LOG_LEVEL_INFO

#ifndef DYN_COMMON_HANDLE
#define DYN_COMMON_HANDLE 2   /* rules: eb_per_time_source(0), rpl_storing(1), default_common(2) */
#endif
#ifndef DYN_SYNC_ASN
#define DYN_SYNC_ASN 0   /* 0: per-node switch at ota_sched_update_begin(); >0: switch at this ASN */
#endif
#ifndef DYN_COMMON_UPDATE_PERIOD
#define DYN_COMMON_UPDATE_PERIOD 11
#endif

static void
set_common_period(uint16_t period)
{
  struct tsch_slotframe *sf = tsch_schedule_get_slotframe_by_handle(DYN_COMMON_HANDLE);
  uint16_t old;
  if(sf == NULL) {
    LOG_WARN("dyncommon: common slotframe %u not found\n", DYN_COMMON_HANDLE);
    return;
  }
  old = sf->size.val;
  if(old == period) {
    return;
  }
  tsch_schedule_remove_slotframe(sf);
  sf = tsch_schedule_add_slotframe(DYN_COMMON_HANDLE, period);
  if(sf == NULL) {
    LOG_WARN("dyncommon: could not re-add common slotframe\n");
    return;
  }
  tsch_schedule_add_link(sf, LINK_OPTION_RX | LINK_OPTION_TX | LINK_OPTION_SHARED,
                         LINK_TYPE_NORMAL, &tsch_broadcast_address,
                         0, ORCHESTRA_DEFAULT_COMMON_CHANNEL_OFFSET, 1);
  LOG_INFO("dyncommon: common slotframe %u -> %u\n", old, period);
}

/* "Announce first, then switch" (realistic version of the synchronized arm):
 * at DYN_ANN_TIME the BR floods a SWITCH message carrying target ASN = now + DYN_ANN_MARGIN slots
 * (link-local multicast UDP, Trickle, so it travels on the normal Orchestra schedule with the 31-slot common cell);
 * the BR starts the firmware dissemination later (OTA_CONF_START_DELAY = DYN_ANN_TIME + margin, set in project-conf.h).
 * Every node that knows the target switches the common slotframe to DYN_COMMON_UPDATE_PERIOD when ASN >= target.
 * Fallback for nodes that missed it: a node that learns the target after it passed, or enters update mode without
 * knowing any target, switches at once. Back to 31 per node at END (as in the other arms). */
#include "net/ipv6/simple-udp.h"
#include "net/routing/routing.h"
#include "lib/trickle-timer.h"
#ifndef DYN_ANN_TIME
#define DYN_ANN_TIME (CLOCK_SECOND * 300)
#endif
#ifndef DYN_ANN_MARGIN
#define DYN_ANN_MARGIN 6000UL   /* slots (10 ms): 60 s */
#endif
#define DYN_ANN_PORT 5690
#define DYN_ANN_MAGIC 0xA6
struct ann_msg { uint8_t magic; uint8_t seq; uint32_t target; uint32_t off; } __attribute__((packed));
#ifndef DYN_LEASE_SLOTS
#define DYN_LEASE_SLOTS 520000UL  /* 5200 s on the short common cell, from the 20-seed common-11 runs (LOG 33k) */
#endif
#ifndef DYN_EXTEND_SLOTS
#define DYN_EXTEND_SLOTS 180000UL /* +1800 s per extension */
#endif
#ifndef DYN_EXTEND_LEAD
#define DYN_EXTEND_LEAD 30000UL   /* BR decides 300 s before the lease ends */
#endif
uint16_t ota_root_done_count(void);
static uint8_t lease_seq; static uint32_t off_asn; static uint8_t returned;
static struct ctimer ext_timer;
static struct simple_udp_connection ann_conn;
static struct trickle_timer ann_tt;
static struct ctimer ann_start_timer, poll_timer;
static uint8_t known, switched;
static uint32_t target_asn;
static void
poll_switch(void *ptr)
{
  if(!known || returned) {
    return;
  }
  if(tsch_is_associated && !switched && tsch_current_asn.ls4b >= target_asn && tsch_current_asn.ls4b < off_asn) {
    switched = 1;
    LOG_INFO("dyncommon: lease switch on at asn %lu (on %lu off %lu seq %u)\n", (unsigned long)tsch_current_asn.ls4b,
             (unsigned long)target_asn, (unsigned long)off_asn, lease_seq);
    set_common_period(DYN_COMMON_UPDATE_PERIOD);
  }
  if(tsch_is_associated && tsch_current_asn.ls4b >= off_asn) {
    returned = 1;
    LOG_INFO("dyncommon: lease ends at asn %lu (off %lu seq %u), back to %u\n", (unsigned long)tsch_current_asn.ls4b,
             (unsigned long)off_asn, lease_seq, ORCHESTRA_COMMON_SHARED_PERIOD);
    set_common_period(ORCHESTRA_COMMON_SHARED_PERIOD);
    return;
  }
  ctimer_set(&poll_timer, CLOCK_SECOND / 20, poll_switch, NULL);
}
static void
ann_send(void *ptr, uint8_t suppress)
{
  struct ann_msg m;
  uip_ipaddr_t mc;
  if(suppress == TRICKLE_TIMER_TX_SUPPRESS || !known || returned) {
    return;
  }
  m.magic = DYN_ANN_MAGIC; m.seq = lease_seq; m.target = target_asn; m.off = off_asn;
  uip_create_linklocal_allnodes_mcast(&mc);
  simple_udp_sendto(&ann_conn, &m, sizeof(m), &mc);
}
static void
ann_rx(struct simple_udp_connection *c, const uip_ipaddr_t *sender_addr, uint16_t sender_port,
       const uip_ipaddr_t *receiver_addr, uint16_t receiver_port, const uint8_t *data, uint16_t datalen)
{
  struct ann_msg m;
  if(datalen != sizeof(m) || returned) {
    return;
  }
  memcpy(&m, data, sizeof(m));
  if(m.magic != DYN_ANN_MAGIC) {
    return;
  }
  if(known && m.seq == lease_seq) {
    trickle_timer_consistency(&ann_tt);
    return;
  }
  if(known && (int8_t)(m.seq - lease_seq) < 0) {
    trickle_timer_inconsistency(&ann_tt); /* neighbour is behind */
    return;
  }
  LOG_INFO("dyncommon: learned lease seq %u on %lu off %lu at asn %lu (%s)\n", m.seq, (unsigned long)m.target,
           (unsigned long)m.off, (unsigned long)tsch_current_asn.ls4b,
           tsch_current_asn.ls4b >= m.target ? "late" : "in time");
  known = 1; lease_seq = m.seq; target_asn = m.target; off_asn = m.off;
  trickle_timer_inconsistency(&ann_tt);
  ctimer_stop(&poll_timer);
  poll_switch(NULL);
}
static void
ext_check(void *ptr)
{
  /* BR only: shortly before the lease ends, extend it while not every node has reported DONE. */
  if(returned) {
    return;
  }
  if(ota_root_done_count() < OTA_EXPECTED_NODES) {
    lease_seq++;
    off_asn += DYN_EXTEND_SLOTS;
    LOG_INFO("dyncommon: BR extends lease seq %u off %lu (done %u)\n", lease_seq, (unsigned long)off_asn,
             ota_root_done_count());
    trickle_timer_inconsistency(&ann_tt);
    ctimer_set(&ext_timer, (clock_time_t)(DYN_EXTEND_SLOTS / 100) * CLOCK_SECOND, ext_check, NULL);
  }
}
static void
ann_start(void *ptr)
{
  known = 1; lease_seq = 1;
  target_asn = tsch_current_asn.ls4b + DYN_ANN_MARGIN;
#if DYN_LEASE_FORMULA
  {
    /* Lease from the BR's direct RPL children n (routes whose next hop is the destination itself):
     * L = 1982 + 304 n + 550 s, fitted on the 20 common-11 runs (180 KB image, this 50-node scenario; LOG 33l). */
    uip_ds6_route_t *r; uint16_t n = 0;
    for(r = uip_ds6_route_head(); r != NULL; r = uip_ds6_route_next(r)) {
      const uip_ipaddr_t *nh = uip_ds6_route_nexthop(r);
      if(nh != NULL && memcmp(&nh->u8[8], &r->ipaddr.u8[8], 8) == 0) {
        n++;
      }
    }
    off_asn = target_asn + (uint32_t)(1982 + 304 * (uint32_t)n + 550) * 100;
    LOG_INFO("dyncommon: lease from formula: BR children %u -> %lu s\n", n, (unsigned long)((off_asn - target_asn) / 100));
  }
#else
  off_asn = target_asn + DYN_LEASE_SLOTS;
#endif
  LOG_INFO("dyncommon: BR announces lease seq 1 on %lu off %lu at asn %lu\n", (unsigned long)target_asn,
           (unsigned long)off_asn, (unsigned long)tsch_current_asn.ls4b);
  trickle_timer_inconsistency(&ann_tt);
  poll_switch(NULL);
  ctimer_set(&ext_timer, (clock_time_t)((DYN_ANN_MARGIN + DYN_LEASE_SLOTS - DYN_EXTEND_LEAD) / 100) * CLOCK_SECOND, ext_check, NULL);
}
void
dyncommon_sync_start(void)
{
  static uint8_t started;
  if(started) {
    return;
  }
  started = 1;
  simple_udp_register(&ann_conn, DYN_ANN_PORT, NULL, DYN_ANN_PORT, ann_rx);
  trickle_timer_config(&ann_tt, CLOCK_SECOND * 2, 5, 1);
  trickle_timer_set(&ann_tt, ann_send, NULL);
  if(NETSTACK_ROUTING.node_is_root()) {
    ctimer_set(&ann_start_timer, DYN_ANN_TIME, ann_start, NULL);
  }
}

void
ota_sched_update_begin(const ota_info_t *info)
{
  LOG_INFO("enter update mode (v%u, %u pages) - dyncommon lease\n", info->version, info->num_pages);
  if(!known && !switched && !returned) {
    /* fallback: update started and no lease known; switch now, return when a lease reaches us or at END */
    LOG_INFO("dyncommon: update begins, no lease known, switching now (fallback)\n");
    switched = 1;
    set_common_period(DYN_COMMON_UPDATE_PERIOD);
  }
}

void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  /* The return to 31 follows the lease end time, not the END message (all nodes switch back together).
   * Only a fallback node that never learned a lease returns at END. */
  LOG_INFO("leave update mode (v%u, image %s) - dyncommon lease\n", info->version, image_ok ? "ok" : "MISSING");
  if(!known && switched && !returned) {
    returned = 1;
    set_common_period(ORCHESTRA_COMMON_SHARED_PERIOD);
  }
}
