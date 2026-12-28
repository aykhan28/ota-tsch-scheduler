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
#define DYN_ANN_MAGIC 0xA5
struct ann_msg { uint8_t magic; uint32_t target; } __attribute__((packed));
static struct simple_udp_connection ann_conn;
static struct trickle_timer ann_tt;
static struct ctimer ann_start_timer, poll_timer;
static uint8_t known, switched, finished;
static uint32_t target_asn;
static void
poll_switch(void *ptr)
{
  if(finished || switched || !known) {
    return;
  }
  if(tsch_is_associated && tsch_current_asn.ls4b >= target_asn) {
    switched = 1;
    LOG_INFO("dyncommon: announced switch at asn %lu (target %lu)\n",
             (unsigned long)tsch_current_asn.ls4b, (unsigned long)target_asn);
    set_common_period(DYN_COMMON_UPDATE_PERIOD);
    return;
  }
  ctimer_set(&poll_timer, CLOCK_SECOND / 20, poll_switch, NULL);
}
static void
ann_send(void *ptr, uint8_t suppress)
{
  struct ann_msg m;
  uip_ipaddr_t mc;
  if(suppress == TRICKLE_TIMER_TX_SUPPRESS || !known || finished) {
    return;
  }
  m.magic = DYN_ANN_MAGIC; m.target = target_asn;
  uip_create_linklocal_allnodes_mcast(&mc);
  simple_udp_sendto(&ann_conn, &m, sizeof(m), &mc);
}
static void
ann_rx(struct simple_udp_connection *c, const uip_ipaddr_t *sender_addr, uint16_t sender_port,
       const uip_ipaddr_t *receiver_addr, uint16_t receiver_port, const uint8_t *data, uint16_t datalen)
{
  struct ann_msg m;
  if(datalen != sizeof(m) || finished) {
    return;
  }
  memcpy(&m, data, sizeof(m));
  if(m.magic != DYN_ANN_MAGIC) {
    return;
  }
  if(known && m.target == target_asn) {
    trickle_timer_consistency(&ann_tt);
    return;
  }
  if(known) {
    trickle_timer_inconsistency(&ann_tt);
    return;
  }
  known = 1; target_asn = m.target;
  LOG_INFO("dyncommon: learned switch target %lu at asn %lu (%s)\n", (unsigned long)target_asn,
           (unsigned long)tsch_current_asn.ls4b, tsch_current_asn.ls4b >= target_asn ? "late" : "in time");
  trickle_timer_inconsistency(&ann_tt);
  poll_switch(NULL);
}
static void
ann_start(void *ptr)
{
  known = 1;
  target_asn = tsch_current_asn.ls4b + DYN_ANN_MARGIN;
  LOG_INFO("dyncommon: BR announces switch target %lu at asn %lu\n", (unsigned long)target_asn,
           (unsigned long)tsch_current_asn.ls4b);
  trickle_timer_inconsistency(&ann_tt);
  poll_switch(NULL);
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
  LOG_INFO("enter update mode (v%u, %u pages) - dyncommon\n", info->version, info->num_pages);
  if(!switched && !finished) {
    LOG_INFO("dyncommon: update begins, %s\n", known ? "waiting for target" : "no switch target known, switching now (fallback)");
    if(!known) {
      switched = 1;
      set_common_period(DYN_COMMON_UPDATE_PERIOD);
    }
  }
}

void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  LOG_INFO("leave update mode (v%u, image %s) - dyncommon\n", info->version, image_ok ? "ok" : "MISSING");
  finished = 1;
  ctimer_stop(&poll_timer);
  set_common_period(ORCHESTRA_COMMON_SHARED_PERIOD);
}
