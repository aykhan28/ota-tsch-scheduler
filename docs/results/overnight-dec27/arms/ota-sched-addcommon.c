/*
 * Diagnostic baseline arm (not part of the repository): Orchestra (fallback off) keeps its 31-slot
 * common cell unchanged; during the update each node ADDS an extra shared slotframe of
 * ADD_COMMON_PERIOD (11) slots with one TX|RX|SHARED link at timeslot 0 on the common channel offset.
 * Trigger: the same per-node hooks v8 uses (ota_sched_update_begin when the node learns of the update,
 * ota_sched_update_end at END). No coordination at start or end: nodes that have and have not added the
 * extra cells still meet on the 31 cell.
 * Which traffic may use the extra cells: unicast frames that Orchestra would put on the common cell
 * (no unicast cell to that neighbour); at enqueue time the frame is bound to whichever of the 31 cell
 * and the extra cell comes first from the current ASN. Broadcasts (DIO, ANNOUNCE, ...) stay on the 31 cell.
 * Rule order: eb_per_time_source (0), unicast_per_neighbor_rpl_storing (1), this rule (2), default_common (3).
 */
#include "contiki.h"
#include "ota-sched.h"
#include "net/mac/tsch/tsch.h"
#include "net/packetbuf.h"
#include "orchestra.h"
#include "sys/log.h"

#define LOG_MODULE "OTA-SCHED"
#define LOG_LEVEL LOG_LEVEL_INFO

#ifndef ADD_COMMON_PERIOD
#define ADD_COMMON_PERIOD 11
#endif

static uint16_t own_handle, common_handle;
static struct tsch_slotframe *extra_sf;
static uint32_t n_extra, n_common;

static void
init(uint16_t sf_handle)
{
  own_handle = sf_handle;
  common_handle = sf_handle + 1; /* default_common is the next rule */
}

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
  d_extra = (ADD_COMMON_PERIOD - asn % ADD_COMMON_PERIOD) % ADD_COMMON_PERIOD;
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

struct orchestra_rule addcommon_rule = {
  init, NULL, select_packet, NULL, NULL, NULL, NULL, "extra common during update", ADD_COMMON_PERIOD,
};

void
ota_sched_update_begin(const ota_info_t *info)
{
  LOG_INFO("enter update mode (v%u, %u pages) - addcommon\n", info->version, info->num_pages);
  if(extra_sf != NULL) {
    return;
  }
  extra_sf = tsch_schedule_add_slotframe(own_handle, ADD_COMMON_PERIOD);
  if(extra_sf == NULL) {
    LOG_WARN("addcommon: could not add the extra slotframe\n");
    return;
  }
  tsch_schedule_add_link(extra_sf, LINK_OPTION_RX | LINK_OPTION_TX | LINK_OPTION_SHARED,
                         LINK_TYPE_NORMAL, &tsch_broadcast_address,
                         0, ORCHESTRA_DEFAULT_COMMON_CHANNEL_OFFSET, 1);
  LOG_INFO("addcommon: extra common slotframe %u (len %u) added\n", own_handle, ADD_COMMON_PERIOD);
}

void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  LOG_INFO("leave update mode (v%u, image %s) - addcommon (unicast on extra %lu, on common %lu)\n", info->version,
           image_ok ? "ok" : "MISSING", (unsigned long)n_extra, (unsigned long)n_common);
  if(extra_sf != NULL) {
    /* packets still bound to the removed slotframe are dropped by tsch-stale-watchdog.c */
    tsch_schedule_remove_slotframe(extra_sf);
    extra_sf = NULL;
    LOG_INFO("addcommon: extra common slotframe removed\n");
  }
}
