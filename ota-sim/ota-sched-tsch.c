/*
 * OTA-aware TSCH scheduler (v1 prototype).
 *
 * Provides the strong ota_sched_update_begin()/ota_sched_update_end() hooks
 * (overriding the weak defaults in ota-sched-default.c) and an Orchestra
 * rule, ota_sched_orchestra_rule, that must be listed in ORCHESTRA_CONF_RULES
 * before the unicast rule (see project-conf.h).
 *
 * Design
 * ------
 * - While an update is active, a dedicated slotframe (handle
 *   OTA_SCHED_SF_HANDLE, length OTA_SCHED_SF_LEN, coprime with the Orchestra
 *   slotframes 397/17/31) carries parent -> child OTA traffic. Its handle is
 *   higher than all Orchestra handles, so on same-type link collisions the
 *   Orchestra EB/unicast/common links keep priority (tsch-schedule.c).
 * - Sender-based cells: a node with at least one RPL child owns
 *   OTA_SCHED_CELLS TX cells. Their timeslots are staggered by the node's
 *   RPL level, level = DAG_RANK(rank), so the page pipeline can advance more
 *   than one hop per slotframe:
 *       timeslot(level, k) = (level * OTA_SCHED_CELLS + k) % OTA_SCHED_SF_LEN
 *   Their channel offset depends on the sender only:
 *       channel_offset(node) = 2 + (node_id % 14)
 *   so sibling subtrees transmit on different channel offsets.
 * - A child installs matching RX cells for its RPL preferred parent, using
 *   the parent's rank as advertised in its last DIO.
 * - Only one link per timeslot is allowed in a TSCH slotframe; if a node's
 *   own TX cell falls on the timeslot of its RX cell, the RX cell wins and
 *   that TX cell is skipped (the page must be received before it is served).
 * - Packet steering: the Orchestra rule tags link-local OTA UDP frames
 *   (UDP port OTA_UDP_PORT, no RPL hop-by-hop option) whose MAC receiver is
 *   one of our RPL children with slotframe = OTA_SCHED_SF_HANDLE and
 *   timeslot = 0xffff (any OTA TX cell). Everything else (REQ to the parent,
 *   DONE/DONE_ACK, RPL, EB, keep-alive) falls through to the standard
 *   Orchestra rules, which keeps the control plane isolated from OTA bursts.
 * - The schedule is refreshed every OTA_SCHED_REFRESH_PERIOD while the update
 *   is active, so parent switches, rank changes and new children are picked
 *   up. When the node's own level changes during an update, the DIO trickle
 *   timer is reset so children learn the new rank (and thus the new TX
 *   timeslots) within one DIO Imin instead of up to Imax.
 * - Packets bound to the OTA slotframe after it is removed (or after a cell
 *   change) are dropped and reported as MAC_TX_ERR by tsch-stale-watchdog.c,
 *   so the OTA layer retransmits them over the restored Orchestra schedule.
 *
 * Requirements: TSCH + Orchestra + RPL Classic in storing mode
 * (OTA_RPL_STORING=1) and TSCH_WITH_LINK_SELECTOR (implied by Orchestra).
 */
#include "contiki.h"
#include "ota.h"
#include "ota-sched.h"
#include "net/packetbuf.h"
#include "net/linkaddr.h"
#include "net/mac/tsch/tsch.h"
#include "net/mac/framer/frame802154.h"
#include "net/ipv6/uip.h"
#include "net/routing/rpl-classic/rpl.h"
#include "net/routing/rpl-classic/rpl-private.h"
#include "orchestra.h"
#include "sys/ctimer.h"
#include "sys/log.h"

#define LOG_MODULE "OTA-SCHED"
#define LOG_LEVEL LOG_LEVEL_INFO

#if !OTA_RPL_STORING
#error "ota-sched-tsch.c requires RPL Classic in storing mode (OTA_RPL_STORING=1)"
#endif
#if !TSCH_WITH_LINK_SELECTOR
#error "ota-sched-tsch.c requires TSCH_WITH_LINK_SELECTOR"
#endif

/*---------------------------------------------------------------------------*/
/* Configuration                                                             */
#ifdef OTA_SCHED_CONF_SF_HANDLE
#define OTA_SCHED_SF_HANDLE OTA_SCHED_CONF_SF_HANDLE
#else
#define OTA_SCHED_SF_HANDLE 10
#endif

/* Slotframe length; must be coprime with the Orchestra slotframe lengths. */
#ifdef OTA_SCHED_CONF_SF_LEN
#define OTA_SCHED_SF_LEN OTA_SCHED_CONF_SF_LEN
#else
#define OTA_SCHED_SF_LEN 7
#endif

/* TX cells per sender (and RX cells per receiver) in the OTA slotframe. */
#ifdef OTA_SCHED_CONF_CELLS
#define OTA_SCHED_CELLS OTA_SCHED_CONF_CELLS
#else
#define OTA_SCHED_CELLS 2
#endif

#ifdef OTA_SCHED_CONF_REFRESH_PERIOD
#define OTA_SCHED_REFRESH_PERIOD OTA_SCHED_CONF_REFRESH_PERIOD
#else
#define OTA_SCHED_REFRESH_PERIOD (CLOCK_SECOND * 2)
#endif

/* Maximum number of direct RPL children tracked. */
#ifdef OTA_SCHED_CONF_MAX_CHILDREN
#define OTA_SCHED_MAX_CHILDREN OTA_SCHED_CONF_MAX_CHILDREN
#else
#define OTA_SCHED_MAX_CHILDREN 16
#endif

#define OTA_SCHED_CH_MIN   2
#define OTA_SCHED_CH_COUNT 14
#define OTA_SCHED_NONE     0xffff

#if OTA_SCHED_CELLS * 2 > OTA_SCHED_SF_LEN
#error "OTA_SCHED_SF_LEN must hold at least 2 * OTA_SCHED_CELLS timeslots"
#endif

/*---------------------------------------------------------------------------*/
/* State                                                                     */
static struct tsch_slotframe *ota_sf;
static uint8_t sched_active;
static struct ctimer refresh_timer;

static linkaddr_t children[OTA_SCHED_MAX_CHILDREN];
static uint8_t num_children;

/* Currently installed configuration (OTA_SCHED_NONE = not installed). */
static uint16_t tx_level = OTA_SCHED_NONE;
static uint16_t rx_level = OTA_SCHED_NONE;
static uint16_t rx_channel = OTA_SCHED_NONE;
static uint8_t num_tx_cells;
/* Own level last seen during this update, to detect rank-level changes. */
static uint16_t last_own_level = OTA_SCHED_NONE;

/*---------------------------------------------------------------------------*/
static uint16_t
channel_offset_of(const linkaddr_t *addr)
{
  return OTA_SCHED_CH_MIN + (addr->u8[LINKADDR_SIZE - 1] % OTA_SCHED_CH_COUNT);
}
/*---------------------------------------------------------------------------*/
static uint16_t
cell_timeslot(uint16_t level, uint8_t k)
{
  return (uint16_t)(((uint32_t)level * OTA_SCHED_CELLS + k) % OTA_SCHED_SF_LEN);
}
/*---------------------------------------------------------------------------*/
static uint16_t
rank_to_level(rpl_rank_t rank, const rpl_instance_t *instance)
{
  if(rank == RPL_INFINITE_RANK || instance == NULL ||
     instance->min_hoprankinc == 0) {
    return OTA_SCHED_NONE;
  }
  return (uint16_t)DAG_RANK(rank, instance);
}
/*---------------------------------------------------------------------------*/
static int
child_index(const linkaddr_t *addr)
{
  uint8_t i;
  for(i = 0; i < num_children; i++) {
    if(linkaddr_cmp(&children[i], addr)) {
      return i;
    }
  }
  return -1;
}
/*---------------------------------------------------------------------------*/
/* Desired configuration derived from the current RPL state. */
struct sched_cfg {
  uint16_t tx_level;   /* OTA_SCHED_NONE: no TX cells */
  uint16_t rx_level;   /* OTA_SCHED_NONE: no RX cells */
  uint16_t rx_channel;
};

static void
compute_cfg(struct sched_cfg *cfg)
{
  rpl_dag_t *dag = rpl_get_any_dag();
  rpl_instance_t *instance;
  rpl_parent_t *parent;

  cfg->tx_level = OTA_SCHED_NONE;
  cfg->rx_level = OTA_SCHED_NONE;
  cfg->rx_channel = OTA_SCHED_NONE;

  if(dag == NULL || dag->instance == NULL) {
    return;
  }
  instance = dag->instance;

  if(num_children > 0) {
    cfg->tx_level = rank_to_level(dag->rank, instance);
  }

  parent = dag->preferred_parent;
  if(parent != NULL) {
    const linkaddr_t *plladdr = rpl_get_parent_lladdr(parent);
    if(plladdr != NULL) {
      cfg->rx_level = rank_to_level(parent->rank, instance);
      if(cfg->rx_level != OTA_SCHED_NONE) {
        cfg->rx_channel = channel_offset_of(plladdr);
      }
    }
  }
}
/*---------------------------------------------------------------------------*/
static void
remove_all_links(void)
{
  struct tsch_link *l;
  if(ota_sf == NULL) {
    return;
  }
  while((l = list_head(ota_sf->links_list)) != NULL) {
    tsch_schedule_remove_link(ota_sf, l);
  }
}
/*---------------------------------------------------------------------------*/
static void
install_cfg(const struct sched_cfg *cfg)
{
  uint8_t k, j;
  uint16_t ts;
  uint16_t own_channel = channel_offset_of(&linkaddr_node_addr);

  remove_all_links();
  num_tx_cells = 0;

  /* RX cells first: they have precedence on timeslot conflicts. */
  if(cfg->rx_level != OTA_SCHED_NONE) {
    for(k = 0; k < OTA_SCHED_CELLS; k++) {
      tsch_schedule_add_link(ota_sf, LINK_OPTION_RX, LINK_TYPE_NORMAL,
                             &tsch_broadcast_address,
                             cell_timeslot(cfg->rx_level, k), cfg->rx_channel, 0);
    }
  }

  if(cfg->tx_level != OTA_SCHED_NONE) {
    for(k = 0; k < OTA_SCHED_CELLS; k++) {
      uint8_t conflict = 0;
      ts = cell_timeslot(cfg->tx_level, k);
      if(cfg->rx_level != OTA_SCHED_NONE) {
        for(j = 0; j < OTA_SCHED_CELLS; j++) {
          if(cell_timeslot(cfg->rx_level, j) == ts) {
            conflict = 1;
            break;
          }
        }
      }
      if(conflict) {
        continue;
      }
      if(tsch_schedule_add_link(ota_sf, LINK_OPTION_TX, LINK_TYPE_NORMAL,
                                &tsch_broadcast_address, ts, own_channel, 0) != NULL) {
        num_tx_cells++;
      }
    }
  }

  tx_level = cfg->tx_level;
  rx_level = cfg->rx_level;
  rx_channel = cfg->rx_channel;

  LOG_INFO("schedule: children=%u tx_level=%u tx_cells=%u ch=%u rx_level=%u rx_ch=%u\n",
           num_children,
           tx_level == OTA_SCHED_NONE ? 0 : tx_level, num_tx_cells, own_channel,
           rx_level == OTA_SCHED_NONE ? 0 : rx_level,
           rx_channel == OTA_SCHED_NONE ? 0 : rx_channel);
}
/*---------------------------------------------------------------------------*/
static void
refresh(void)
{
  struct sched_cfg cfg;
  rpl_dag_t *dag;
  uint16_t own_level;

  if(!sched_active || ota_sf == NULL) {
    return;
  }

  /* Make children learn a changed own level quickly (RPL Classic resets the
   * DIO timer on parent switches only, not on rank changes). */
  dag = rpl_get_any_dag();
  if(dag != NULL && dag->instance != NULL) {
    own_level = rank_to_level(dag->rank, dag->instance);
    if(own_level != OTA_SCHED_NONE && last_own_level != OTA_SCHED_NONE &&
       own_level != last_own_level && num_children > 0) {
      LOG_INFO("level changed %u -> %u, resetting DIO timer\n",
               last_own_level, own_level);
      rpl_reset_dio_timer(dag->instance);
    }
    last_own_level = own_level;
  }

  compute_cfg(&cfg);
  if(cfg.tx_level != tx_level || cfg.rx_level != rx_level ||
     cfg.rx_channel != rx_channel) {
    install_cfg(&cfg);
  }
}
/*---------------------------------------------------------------------------*/
static void
refresh_timer_cb(void *ptr)
{
  refresh();
  if(sched_active) {
    ctimer_set(&refresh_timer, OTA_SCHED_REFRESH_PERIOD, refresh_timer_cb, NULL);
  }
}
/*---------------------------------------------------------------------------*/
/* Scheduler hooks (strong definitions)                                      */
void
ota_sched_update_begin(const ota_info_t *info)
{
  if(sched_active) {
    return;
  }
  ota_sf = tsch_schedule_add_slotframe(OTA_SCHED_SF_HANDLE, OTA_SCHED_SF_LEN);
  if(ota_sf == NULL) {
    LOG_ERR("cannot add OTA slotframe (handle %u); keeping Orchestra schedule\n",
            OTA_SCHED_SF_HANDLE);
    return;
  }
  sched_active = 1;
  tx_level = rx_level = rx_channel = OTA_SCHED_NONE;
  last_own_level = OTA_SCHED_NONE;
  num_tx_cells = 0;

  LOG_INFO("enter update mode (v%u, %u pages): OTA slotframe handle %u len %u cells %u\n",
           info->version, info->num_pages,
           OTA_SCHED_SF_HANDLE, OTA_SCHED_SF_LEN, OTA_SCHED_CELLS);

  refresh();
  ctimer_set(&refresh_timer, OTA_SCHED_REFRESH_PERIOD, refresh_timer_cb, NULL);
}
/*---------------------------------------------------------------------------*/
void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  if(!sched_active) {
    return;
  }
  sched_active = 0;
  ctimer_stop(&refresh_timer);
  if(ota_sf != NULL) {
    /* Removes all OTA links; packets still bound to the slotframe are
     * dropped with MAC_TX_ERR by tsch-stale-watchdog.c. */
    tsch_schedule_remove_slotframe(ota_sf);
    ota_sf = NULL;
  }
  num_tx_cells = 0;
  tx_level = rx_level = rx_channel = OTA_SCHED_NONE;

  LOG_INFO("leave update mode (v%u, image %s): Orchestra schedule restored\n",
           info->version, image_ok ? "ok" : "MISSING");
}
/*---------------------------------------------------------------------------*/
/* Orchestra rule                                                            */
static void
rule_init(uint16_t slotframe_handle)
{
  /* The OTA slotframe is created on demand with OTA_SCHED_SF_HANDLE; the
   * handle Orchestra assigns to this rule (its index) is intentionally
   * unused, so the OTA slotframe keeps the lowest link priority. */
  (void)slotframe_handle;
  num_children = 0;
}
/*---------------------------------------------------------------------------*/
static void
rule_child_added(const linkaddr_t *addr)
{
  if(addr == NULL || child_index(addr) >= 0) {
    return;
  }
  if(num_children < OTA_SCHED_MAX_CHILDREN) {
    linkaddr_copy(&children[num_children++], addr);
  }
}
/*---------------------------------------------------------------------------*/
static void
rule_child_removed(const linkaddr_t *addr)
{
  int i = addr != NULL ? child_index(addr) : -1;
  if(i >= 0) {
    num_children--;
    if(i != num_children) {
      linkaddr_copy(&children[i], &children[num_children]);
    }
  }
}
/*---------------------------------------------------------------------------*/
static int
rule_select_packet(uint16_t *slotframe, uint16_t *timeslot, uint16_t *channel_offset)
{
  const linkaddr_t *dest;

  if(!sched_active || ota_sf == NULL || num_tx_cells == 0) {
    return 0;
  }
  if(packetbuf_attr(PACKETBUF_ATTR_FRAME_TYPE) != FRAME802154_DATAFRAME) {
    return 0;
  }
  /* Link-local OTA UDP only (sicslowpan sets these attributes because
   * Orchestra registers a netstack sniffer). Routed DONE/DONE_ACK carry an
   * RPL hop-by-hop option and therefore stay on the Orchestra schedule. */
  if(packetbuf_attr(PACKETBUF_ATTR_NETWORK_ID) != UIP_PROTO_UDP ||
     packetbuf_attr(PACKETBUF_ATTR_CHANNEL) != UIP_HTONS(OTA_UDP_PORT)) {
    return 0;
  }
  dest = packetbuf_addr(PACKETBUF_ADDR_RECEIVER);
  if(dest == NULL || linkaddr_cmp(dest, &linkaddr_null) || child_index(dest) < 0) {
    return 0;
  }
  if(slotframe != NULL) {
    *slotframe = OTA_SCHED_SF_HANDLE;
  }
  if(timeslot != NULL) {
    *timeslot = 0xffff; /* any OTA TX cell */
  }
  (void)channel_offset; /* use the link's channel offset */
  return 1;
}
/*---------------------------------------------------------------------------*/
struct orchestra_rule ota_sched_orchestra_rule = {
  rule_init,
  NULL,                 /* new_time_source */
  rule_select_packet,
  rule_child_added,
  rule_child_removed,
  NULL,                 /* neighbor_updated */
  NULL,                 /* root_node_updated */
  "ota sched tsch",
  OTA_SCHED_SF_LEN,
};
/*---------------------------------------------------------------------------*/
