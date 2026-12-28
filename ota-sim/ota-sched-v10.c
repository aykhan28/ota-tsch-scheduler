/*
 * OTA-aware TSCH scheduler, v10 (step 1 of the v10 plan, docs/notes/v10-plan.md).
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
 *     on the 31 cell, so nodes that have and have not added the extra cells
 *     still hear each other. No coordination at start or end.
 *     This is the overnight "addc11" arm (Dec 27), unchanged.
 *   OTA_MODE_DEDICATED (1) and OTA_MODE_MIXED (2): not implemented yet (next
 *     plan steps). A node that receives them logs a warning and uses mode 0.
 *
 * Trigger: ota_sched_update_begin() when the node learns of the update,
 * ota_sched_update_end() at END (same per-node hooks as v8).
 * Rule order (project-conf.h): eb_per_time_source (0),
 * unicast_per_neighbor_rpl_storing (1), this rule (2), default_common (3).
 * OTA requests go to the RPL preferred parent only (as v8 during updates and
 * the fallback-off Orchestra baseline).
 */
#include "contiki.h"
#include "ota-sched.h"
#include "net/mac/tsch/tsch.h"
#include "net/packetbuf.h"
#include "orchestra.h"
#include "sys/log.h"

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

static uint16_t own_handle, common_handle;
static struct tsch_slotframe *extra_sf;
static uint8_t active_mode;
static uint32_t n_extra, n_common;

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
/* Orchestra rule                                                            */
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
/* Hooks called by ota.c                                                     */
/*---------------------------------------------------------------------------*/
void
ota_sched_update_begin(const ota_info_t *info)
{
  active_mode = info->mode;
  if(active_mode != OTA_MODE_EXTRA_COMMON) {
    LOG_WARN("v10: mode %u not implemented yet, using default mode %u\n",
             info->mode, OTA_MODE_DEFAULT);
    active_mode = OTA_MODE_DEFAULT;
  }
  LOG_INFO("enter update mode (v%u, %u pages) - v10 mode %u (announced %u)\n",
           info->version, info->num_pages, active_mode, info->mode);
  extra_common_add();
}
/*---------------------------------------------------------------------------*/
void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  LOG_INFO("leave update mode (v%u, image %s) - v10 mode %u (unicast on extra %lu, on common %lu)\n",
           info->version, image_ok ? "ok" : "MISSING", active_mode,
           (unsigned long)n_extra, (unsigned long)n_common);
  extra_common_remove();
}
/*---------------------------------------------------------------------------*/
uint8_t
ota_sched_alt_source_allowed(void)
{
  return OTA_V10_ALT_SOURCE;
}
/*---------------------------------------------------------------------------*/
