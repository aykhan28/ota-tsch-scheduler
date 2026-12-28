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

#if DYN_SYNC_ASN > 0
/* Synchronized variant: every node switches to the short common slotframe at the
 * same network time (ASN >= DYN_SYNC_ASN, polled every 50 ms, so all nodes switch
 * within ~5 slots of each other), independent of when it learns about the update.
 * In the simulation the update start time is fixed (OTA_START_DELAY = 300 s), so this
 * is an oracle: the switch time is known in advance, as if announced ahead with an ASN. */
static struct ctimer sync_timer;
static uint8_t synced;
static void
sync_poll(void *ptr)
{
  if(!synced && tsch_is_associated && tsch_current_asn.ls4b >= (uint32_t)DYN_SYNC_ASN) {
    synced = 1;
    LOG_INFO("dyncommon: sync switch at asn %lu\n", (unsigned long)tsch_current_asn.ls4b);
    set_common_period(DYN_COMMON_UPDATE_PERIOD);
    return;
  }
  if(!synced) {
    ctimer_set(&sync_timer, CLOCK_SECOND / 20, sync_poll, NULL);
  }
}
void
dyncommon_sync_start(void)
{
  static uint8_t started;
  if(!started) {
    started = 1;
    ctimer_set(&sync_timer, CLOCK_SECOND / 20, sync_poll, NULL);
  }
}
#endif

void
ota_sched_update_begin(const ota_info_t *info)
{
  LOG_INFO("enter update mode (v%u, %u pages) - dyncommon\n", info->version, info->num_pages);
#if DYN_SYNC_ASN == 0
  set_common_period(DYN_COMMON_UPDATE_PERIOD);
#endif
}

void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  LOG_INFO("leave update mode (v%u, image %s) - dyncommon\n", info->version, image_ok ? "ok" : "MISSING");
#if DYN_SYNC_ASN > 0
  synced = 1;
  ctimer_stop(&sync_timer);
#endif
  set_common_period(ORCHESTRA_COMMON_SHARED_PERIOD);
}
