/*
 * OTA-aware TSCH scheduler, v4: rank-independent parent-ID schedule.
 *
 * Between ANNOUNCE(UPDATE) and ANNOUNCE(END) a dedicated OTA slotframe
 * (handle 10, prime length 11) is added on top of the unmodified Orchestra
 * schedule (EB 397, unicast 17, common 31; 11 is coprime to all three).
 * Link-local OTA UDP frames from a parent to one of its RPL children are
 * steered into it by an Orchestra rule; all other traffic, including RPL
 * control and routed DONE messages, stays on Orchestra.
 *
 * Cell placement depends only on static node IDs, never on RPL rank:
 *
 *   primary   ts0 = (3 * id) % 11        ch0 = 2 + (id % 14)
 *   secondary ts1 = (3 * id + 5) % 11    ch1 = 2 + ((id + 7) % 14)
 *
 * A parent transmits in its primary cell when it has at least one child,
 * and additionally in its secondary cell when it has at least two children
 * (relieves high-fanout relays; leaves and single-child parents keep the
 * slotframe at 1/11 occupancy). A child listens in both cells of its
 * preferred parent, since it cannot know the parent's child count; idle
 * listening costs only the RX guard time. Rank changes of the parent move
 * nothing; only a parent switch moves the child's RX cells.
 *
 * Timeslot conflicts on an intermediate node (own TX cell == a parent RX
 * cell): RX wins and the other own TX cell is used instead. If both own
 * cells collide (own ID == parent ID mod 11), the parent's secondary RX
 * cell is given up for own TX; the parent's primary cell is always heard.
 *
 * Safeguards kept from v2:
 *  - early RX shutdown: once all pages are held and verified, the parent
 *    RX cells are removed while own TX cells keep serving children;
 *  - parent-loss guard: no TSCH association, no DAG or no preferred parent
 *    (non-root) -> the OTA slotframe is emptied until the node re-joins;
 *  - uplink watchdog: repeated OTA timeouts without page progress clear
 *    orchestra_parent_knows_us and trigger a DAO;
 *  - clean teardown: the OTA slotframe is removed at ANNOUNCE(END).
 *
 * No RPL or TSCH control-plane parameter is changed (no DIO timer resets,
 * no objective-function, DAO-ACK, keep-alive or EB-period overrides).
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

/*---------------------------------------------------------------------------*/
/* Configuration                                                             */
/* Handle above Orchestra's (0..3): lowest priority on overlapping links. */
#ifdef OTA_SCHED_CONF_SF_HANDLE
#define OTA_SCHED_SF_HANDLE OTA_SCHED_CONF_SF_HANDLE
#else
#define OTA_SCHED_SF_HANDLE 10
#endif

/* Prime, coprime to the Orchestra periods 397, 17 and 31. */
#ifdef OTA_SCHED_CONF_SF_LEN
#define OTA_SCHED_SF_LEN OTA_SCHED_CONF_SF_LEN
#else
#define OTA_SCHED_SF_LEN 11
#endif

#define OTA_SCHED_TS_STRIDE         3
#define OTA_SCHED_TS_SECONDARY      5
#define OTA_SCHED_CH_MIN            2
#define OTA_SCHED_CH_COUNT          14
#define OTA_SCHED_CH_SECONDARY      7
#define OTA_SCHED_NUM_CELLS         2

/* Minimum number of children before a parent also uses its secondary cell. */
#ifdef OTA_SCHED_CONF_SECONDARY_MIN_CHILDREN
#define OTA_SCHED_SECONDARY_MIN_CHILDREN OTA_SCHED_CONF_SECONDARY_MIN_CHILDREN
#else
#define OTA_SCHED_SECONDARY_MIN_CHILDREN 2
#endif

/* Shared TX cells back off after a failed transmission. */
#ifdef OTA_SCHED_CONF_SHARED_TX
#define OTA_SCHED_SHARED_TX OTA_SCHED_CONF_SHARED_TX
#else
#define OTA_SCHED_SHARED_TX 1
#endif

#ifdef OTA_SCHED_CONF_REFRESH_PERIOD
#define OTA_SCHED_REFRESH_PERIOD OTA_SCHED_CONF_REFRESH_PERIOD
#else
#define OTA_SCHED_REFRESH_PERIOD (CLOCK_SECOND * 2)
#endif

#ifdef OTA_SCHED_CONF_MAX_CHILDREN
#define OTA_SCHED_MAX_CHILDREN OTA_SCHED_CONF_MAX_CHILDREN
#else
#define OTA_SCHED_MAX_CHILDREN 16
#endif

/* Uplink watchdog: OTA timeouts without page progress before recovery,
 * and minimum time between two recoveries. */
#ifdef OTA_SCHED_CONF_UPLINK_STALL_TIMEOUTS
#define OTA_SCHED_UPLINK_STALL_TIMEOUTS OTA_SCHED_CONF_UPLINK_STALL_TIMEOUTS
#else
#define OTA_SCHED_UPLINK_STALL_TIMEOUTS 3
#endif
#ifdef OTA_SCHED_CONF_UPLINK_RECOVERY_GAP
#define OTA_SCHED_UPLINK_RECOVERY_GAP OTA_SCHED_CONF_UPLINK_RECOVERY_GAP
#else
#define OTA_SCHED_UPLINK_RECOVERY_GAP (CLOCK_SECOND * 30)
#endif

#define OTA_SCHED_NONE 0xffff

/*---------------------------------------------------------------------------*/
static struct tsch_slotframe *ota_sf;
static uint8_t sched_active;
static struct ctimer refresh_timer;

/* RPL children reported by Orchestra (storing mode). */
static linkaddr_t children[OTA_SCHED_MAX_CHILDREN];
static uint8_t num_children;

/* Desired / installed configuration. Cell sets are bitmasks over the cell
 * index k (bit 0: primary, bit 1: secondary). */
struct sched_cfg {
  uint8_t tx_cells;    /* own cells */
  uint8_t rx_cells;    /* cells of the preferred parent */
  uint16_t parent_id;  /* OTA_SCHED_NONE: no RX cells */
};
static struct sched_cfg installed = { 0, 0, OTA_SCHED_NONE };

static uint16_t uplink_base_pages;
static uint16_t uplink_base_timeouts;
static clock_time_t uplink_last_recovery;
static uint8_t uplink_recovered_once;
static uint16_t uplink_recoveries;

/*---------------------------------------------------------------------------*/
/* Cooja stores the 16-bit mote ID big-endian in every byte pair of the
 * link-layer address (arch/platform/cooja/platform.c). */
static uint16_t
node_id_of(const linkaddr_t *addr)
{
  return ((uint16_t)addr->u8[LINKADDR_SIZE - 2] << 8) |
         addr->u8[LINKADDR_SIZE - 1];
}
/*---------------------------------------------------------------------------*/
static uint16_t
cell_timeslot(uint16_t id, uint8_t k)
{
  return (uint16_t)(((uint32_t)id * OTA_SCHED_TS_STRIDE +
                     (k ? OTA_SCHED_TS_SECONDARY : 0)) % OTA_SCHED_SF_LEN);
}
/*---------------------------------------------------------------------------*/
static uint16_t
cell_channel(uint16_t id, uint8_t k)
{
  return OTA_SCHED_CH_MIN +
         ((id + (k ? OTA_SCHED_CH_SECONDARY : 0)) % OTA_SCHED_CH_COUNT);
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
static uint8_t
image_complete(void)
{
  const ota_info_t *info = ota_get_info();
  return info != NULL && info->num_pages > 0 &&
         ota_pages_complete() >= info->num_pages;
}
/*---------------------------------------------------------------------------*/
/* Bitmask of the parent RX cells (index j) that occupy timeslot ts. */
static uint8_t
rx_cells_at(const struct sched_cfg *cfg, uint16_t ts)
{
  uint8_t j, mask = 0;
  for(j = 0; j < OTA_SCHED_NUM_CELLS; j++) {
    if((cfg->rx_cells & (1 << j)) && cell_timeslot(cfg->parent_id, j) == ts) {
      mask |= 1 << j;
    }
  }
  return mask;
}
/*---------------------------------------------------------------------------*/
static void
compute_cfg(struct sched_cfg *cfg)
{
  rpl_dag_t *dag = rpl_get_any_dag();
  const linkaddr_t *parent_addr = NULL;
  uint16_t own_id = node_id_of(&linkaddr_node_addr);
  uint8_t is_root;
  uint8_t k;

  cfg->tx_cells = 0;
  cfg->rx_cells = 0;
  cfg->parent_id = OTA_SCHED_NONE;

  /* Parent-loss guard: without TSCH association, a DAG or (non-root) a
   * preferred parent every OTA cell is stale; keep the slotframe empty. */
  if(!tsch_is_associated || dag == NULL || dag->instance == NULL ||
     dag->rank == RPL_INFINITE_RANK) {
    return;
  }
  is_root = dag->rank == ROOT_RANK(dag->instance);
  if(!is_root) {
    if(dag->preferred_parent == NULL) {
      return;
    }
    parent_addr = rpl_get_parent_lladdr(dag->preferred_parent);
    if(parent_addr == NULL || linkaddr_cmp(parent_addr, &linkaddr_null)) {
      return;
    }
  }

  if(num_children > 0) {
    cfg->tx_cells = 1;
    if(num_children >= OTA_SCHED_SECONDARY_MIN_CHILDREN) {
      cfg->tx_cells |= 2;
    }
  }

  /* Early RX shutdown: a node holding the verified image stops listening
   * to its parent; own TX cells stay until the global END. */
  if(parent_addr != NULL && !image_complete()) {
    cfg->parent_id = node_id_of(parent_addr);
    cfg->rx_cells = (1 << OTA_SCHED_NUM_CELLS) - 1;
  }

  if(cfg->tx_cells == 0 || cfg->rx_cells == 0) {
    return;
  }

  /* Conflict resolution: RX wins; a blocked own cell is replaced by the
   * other own cell when that one is free. */
  for(k = 0; k < OTA_SCHED_NUM_CELLS; k++) {
    if((cfg->tx_cells & (1 << k)) &&
       rx_cells_at(cfg, cell_timeslot(own_id, k))) {
      cfg->tx_cells &= ~(1 << k);
    }
  }
  if(cfg->tx_cells == 0) {
    for(k = 0; k < OTA_SCHED_NUM_CELLS; k++) {
      if(!rx_cells_at(cfg, cell_timeslot(own_id, k))) {
        cfg->tx_cells = 1 << k;
        break;
      }
    }
  }
  if(cfg->tx_cells == 0) {
    /* Both own cells collide (own ID == parent ID mod L): give up the
     * parent's secondary RX cell; its primary cell is always heard. */
    cfg->rx_cells &= ~2;
    for(k = 0; k < OTA_SCHED_NUM_CELLS; k++) {
      if(!rx_cells_at(cfg, cell_timeslot(own_id, k))) {
        cfg->tx_cells = 1 << k;
        break;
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
  uint16_t own_id = node_id_of(&linkaddr_node_addr);
  uint8_t k;
  uint8_t tx_ok = 0;

  remove_all_links();

  for(k = 0; k < OTA_SCHED_NUM_CELLS; k++) {
    if(cfg->rx_cells & (1 << k)) {
      tsch_schedule_add_link(ota_sf, LINK_OPTION_RX, LINK_TYPE_NORMAL,
                             &tsch_broadcast_address,
                             cell_timeslot(cfg->parent_id, k),
                             cell_channel(cfg->parent_id, k), 0);
    }
  }
  for(k = 0; k < OTA_SCHED_NUM_CELLS; k++) {
    if(cfg->tx_cells & (1 << k)) {
      if(tsch_schedule_add_link(ota_sf,
                                LINK_OPTION_TX | (OTA_SCHED_SHARED_TX ? LINK_OPTION_SHARED : 0),
                                LINK_TYPE_NORMAL, &tsch_broadcast_address,
                                cell_timeslot(own_id, k),
                                cell_channel(own_id, k), 0) != NULL) {
        tx_ok |= 1 << k;
      }
    }
  }

  installed = *cfg;
  installed.tx_cells = tx_ok;

  LOG_INFO("schedule: children=%u tx_cells=0x%x rx_parent=%u rx_cells=0x%x\n",
           num_children, installed.tx_cells,
           installed.parent_id == OTA_SCHED_NONE ? 0 : installed.parent_id,
           installed.rx_cells);
}
/*---------------------------------------------------------------------------*/
/* Uplink watchdog (from v2). In Orchestra sender-based storing mode a child
 * sends to its parent in the child's own unicast cell once the parent has
 * MAC-ACKed a DAO, and the parent listens there only while it holds a route
 * via the child. A lost DAO refresh can leave the child transmitting into a
 * cell nobody listens to. When OTA requests keep timing out without page
 * progress, fall back to the common slot and schedule a DAO. */
static void
uplink_watchdog(rpl_dag_t *dag)
{
  const ota_stats_t *st = ota_get_stats();
  uint16_t pages = ota_pages_complete();

  if(st == NULL || dag == NULL || dag->instance == NULL ||
     dag->preferred_parent == NULL || !tsch_is_associated || image_complete()) {
    if(st != NULL) {
      uplink_base_pages = pages;
      uplink_base_timeouts = st->timeouts;
    }
    return;
  }
  if(pages != uplink_base_pages) {
    uplink_base_pages = pages;
    uplink_base_timeouts = st->timeouts;
    return;
  }
  if((uint16_t)(st->timeouts - uplink_base_timeouts) < OTA_SCHED_UPLINK_STALL_TIMEOUTS) {
    return;
  }
  if(uplink_recovered_once &&
     clock_time() - uplink_last_recovery < OTA_SCHED_UPLINK_RECOVERY_GAP) {
    return;
  }
  uplink_recovered_once = 1;
  uplink_last_recovery = clock_time();
  uplink_base_timeouts = st->timeouts;
  uplink_recoveries++;
  LOG_INFO("uplink stalled (%u timeouts at page %u): DAO via common slot (#%u, knew_us=%d)\n",
           OTA_SCHED_UPLINK_STALL_TIMEOUTS, pages, uplink_recoveries,
           orchestra_parent_knows_us);
  orchestra_parent_knows_us = 0;
  rpl_schedule_dao_immediately(dag->instance);
}
/*---------------------------------------------------------------------------*/
static void
refresh(void)
{
  struct sched_cfg cfg;

  if(!sched_active || ota_sf == NULL) {
    return;
  }
  uplink_watchdog(rpl_get_any_dag());

  compute_cfg(&cfg);
  if(cfg.tx_cells != installed.tx_cells || cfg.rx_cells != installed.rx_cells ||
     cfg.parent_id != installed.parent_id) {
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
  uint16_t own_id = node_id_of(&linkaddr_node_addr);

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
  installed.tx_cells = 0;
  installed.rx_cells = 0;
  installed.parent_id = OTA_SCHED_NONE;
  uplink_base_pages = ota_pages_complete();
  uplink_base_timeouts = ota_get_stats() != NULL ? ota_get_stats()->timeouts : 0;
  uplink_recovered_once = 0;
  uplink_recoveries = 0;

  LOG_INFO("enter update mode (v%u, %u pages): OTA slotframe handle %u len %u, own cells ts %u/%u ch %u/%u\n",
           info->version, info->num_pages, OTA_SCHED_SF_HANDLE, OTA_SCHED_SF_LEN,
           cell_timeslot(own_id, 0), cell_timeslot(own_id, 1),
           cell_channel(own_id, 0), cell_channel(own_id, 1));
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
  installed.tx_cells = 0;
  installed.rx_cells = 0;
  installed.parent_id = OTA_SCHED_NONE;

  LOG_INFO("leave update mode (v%u, image %s): Orchestra schedule restored\n",
           info->version, image_ok ? "ok" : "MISSING");
}
/*---------------------------------------------------------------------------*/
/* Orchestra rule                                                            */
static void
rule_init(uint16_t slotframe_handle)
{
  /* The OTA slotframe is created on demand with OTA_SCHED_SF_HANDLE; the
   * handle Orchestra assigns to this rule is intentionally unused. */
  (void)slotframe_handle;
  num_children = 0;
}
/*---------------------------------------------------------------------------*/
static void
rule_new_time_source(const struct tsch_neighbor *old, const struct tsch_neighbor *new)
{
  /* Time source lost or changed: re-evaluate the OTA cells now. */
  (void)old;
  (void)new;
  refresh();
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

  if(!sched_active || ota_sf == NULL || installed.tx_cells == 0) {
    return 0;
  }
  if(packetbuf_attr(PACKETBUF_ATTR_FRAME_TYPE) != FRAME802154_DATAFRAME) {
    return 0;
  }
  /* Link-local OTA UDP only. Routed DONE/DONE_ACK carry an RPL hop-by-hop
   * option and therefore stay on the Orchestra schedule. */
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
  rule_new_time_source,
  rule_select_packet,
  rule_child_added,
  rule_child_removed,
  NULL,                 /* neighbor_updated */
  NULL,                 /* root_node_updated */
  "ota sched tsch",
  OTA_SCHED_SF_LEN,
};
/*---------------------------------------------------------------------------*/
