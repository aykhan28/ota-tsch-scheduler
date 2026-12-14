/*
 * OTA-aware TSCH scheduler (v3).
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
 *   up.
 * - v3 advertised-level latch: a node's TX level is derived from the rank it
 *   last advertised in a multicast DIO (captured when the DIO is queued, in
 *   rule_select_packet()), not from its live, ETX-driven rank. Children
 *   derive their RX level from the same DIO (parent->rank), so both sides
 *   change together, only at DIO events, and no DIO-timer reset is needed.
 *   v1/v2 reset the DIO timer on every live level change, which turned ETX
 *   noise at high-fanout relays into DIO bursts and rank-churn cascades.
 * - v3 also shortens the EB period to OTA_SCHED_EB_PERIOD during an update
 *   so desynchronised nodes re-join quickly, and restores it at the end.
 * - v2 Orchestra alignment (OTA_SCHED_ALIGN_ORCHESTRA, experimental, default
 *   0, see the configuration section for why it is off): the OTA
 *   slotframe length equals the Orchestra unicast period (17) and OTA cells
 *   are never placed on the Orchestra sender-based timeslots of the node, its
 *   parent or its children, so OTA bursts cannot deafen the control plane
 *   (TSCH TX links always win over RX links). Default 3 cells per sender.
 *   With alignment disabled a coprime length is used (default 7, 2 cells).
 * - v2 shared OTA TX cells (OTA_SCHED_SHARED_TX, default 1): collisions
 *   trigger the TSCH CSMA backoff instead of repeating every slotframe.
 * - v2 uplink watchdog: repeated OTA request timeouts without page progress
 *   clear orchestra_parent_knows_us and trigger a DAO, which repairs the
 *   Orchestra sender-based deadlock where the parent has dropped the route
 *   (and its RX cell) for a child that still transmits in its own cell.
 * - v2 early RX shutdown: once all pages are held and verified
 *   (ota_pages_complete() >= num_pages) a node removes its RX cells for the
 *   parent and keeps only its own TX cells to serve its children.
 * - v2 parent-loss / desync guard: without TSCH association, an RPL DAG or a
 *   finite rank, all OTA cells are removed until the node re-joins; a TSCH
 *   time-source change triggers an immediate re-evaluation.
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
#include "net/ipv6/uip-icmp6.h"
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

/* v2: align the OTA slotframe with the Orchestra unicast slotframe (same
 * length, so both map ASN -> timeslot identically). A node then knows the
 * exact timeslots of its own, its parent's and its children's Orchestra
 * sender-based cells and never places an OTA cell on them. This matters
 * because a TSCH TX link always beats an RX link: an unaligned (coprime) OTA
 * TX cell periodically deafens a busy parent to its children's DAO/REQ/
 * keep-alive frames, which inflates ETX and destabilises RPL in dense
 * networks. 0 = v1 behaviour (coprime length, no avoidance).
 *
 * Disabled by default: in test-small.csc it was ~45x slower than the
 * coprime layout. With aligned slotframes every timeslot conflict becomes
 * permanent, and a child's Orchestra RX cell for one of ITS children
 * (handle 2) always wins over the OTA RX cell (handle 10) on the same
 * timeslot. The parent cannot know its grandchildren's timeslots, so some
 * parent->child OTA cells are never heard. With a coprime length such
 * conflicts rotate over time and are never permanent. */
#ifdef OTA_SCHED_CONF_ALIGN_ORCHESTRA
#define OTA_SCHED_ALIGN_ORCHESTRA OTA_SCHED_CONF_ALIGN_ORCHESTRA
#else
#define OTA_SCHED_ALIGN_ORCHESTRA 0
#endif

/* Slotframe length. Aligned mode: the Orchestra unicast period. Otherwise it
 * must be coprime with the Orchestra slotframe lengths. */
#ifdef OTA_SCHED_CONF_SF_LEN
#define OTA_SCHED_SF_LEN OTA_SCHED_CONF_SF_LEN
#elif OTA_SCHED_ALIGN_ORCHESTRA
#define OTA_SCHED_SF_LEN ORCHESTRA_UNICAST_PERIOD
#else
#define OTA_SCHED_SF_LEN 7
#endif

/* TX cells per sender (and RX cells per receiver) in the OTA slotframe. */
#ifdef OTA_SCHED_CONF_CELLS
#define OTA_SCHED_CELLS OTA_SCHED_CONF_CELLS
#elif OTA_SCHED_ALIGN_ORCHESTRA
#define OTA_SCHED_CELLS 3
#else
#define OTA_SCHED_CELLS 2
#endif

/* v2: mark OTA TX cells as shared so a failed transmission triggers the TSCH
 * CSMA backoff. Parents at the same level whose node IDs map to the same
 * channel offset otherwise collide on every slotframe without recovery. */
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

/* Maximum number of direct RPL children tracked. */
#ifdef OTA_SCHED_CONF_MAX_CHILDREN
#define OTA_SCHED_MAX_CHILDREN OTA_SCHED_CONF_MAX_CHILDREN
#else
#define OTA_SCHED_MAX_CHILDREN 16
#endif

/* v2 uplink watchdog: number of OTA request timeouts without page progress
 * after which the node assumes its parent no longer listens in its
 * Orchestra cell, and minimum time between two recoveries. */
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

/* v3: EB period while an update is active (restored to TSCH_EB_PERIOD). */
#ifdef OTA_SCHED_CONF_EB_PERIOD
#define OTA_SCHED_EB_PERIOD OTA_SCHED_CONF_EB_PERIOD
#else
#define OTA_SCHED_EB_PERIOD (CLOCK_SECOND * 4)
#endif

/* v3 dual-level transition: after the advertised level changes, keep TX
 * cells for the previous level until this many DIOs carried the new level
 * and at least OTA_SCHED_PREV_LEVEL_HOLD has elapsed. Multicast DIOs are not
 * acknowledged, so a child may miss the DIO that announced the change and
 * keep listening on the old cells until the next Trickle DIO. */
#ifdef OTA_SCHED_CONF_PREV_LEVEL_DIOS
#define OTA_SCHED_PREV_LEVEL_DIOS OTA_SCHED_CONF_PREV_LEVEL_DIOS
#else
#define OTA_SCHED_PREV_LEVEL_DIOS 3
#endif
#ifdef OTA_SCHED_CONF_PREV_LEVEL_HOLD
#define OTA_SCHED_PREV_LEVEL_HOLD OTA_SCHED_CONF_PREV_LEVEL_HOLD
#else
#define OTA_SCHED_PREV_LEVEL_HOLD (CLOCK_SECOND * 120)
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
/* Incremented on every child-set change (aligned mode avoids the children's
 * Orchestra cells, so the schedule depends on the child set). */
static uint8_t children_gen;
static uint8_t installed_children_gen;

/* Currently installed configuration (OTA_SCHED_NONE = not installed). */
static uint16_t tx_level = OTA_SCHED_NONE;
static uint16_t tx_level2 = OTA_SCHED_NONE;
static uint16_t rx_level = OTA_SCHED_NONE;
static uint16_t rx_channel = OTA_SCHED_NONE;
static uint8_t num_tx_cells;
static linkaddr_t installed_parent;
/* v3 advertised level: level of the rank carried by the last multicast DIO
 * this node queued, the previous advertised level, how many DIOs carried
 * the current level, and when it changed. */
static uint16_t adv_level = OTA_SCHED_NONE;
static uint16_t adv_prev_level = OTA_SCHED_NONE;
static uint8_t adv_dio_count;
static clock_time_t adv_change_time;

/* Uplink watchdog state. */
static uint16_t uplink_base_pages;
static uint16_t uplink_base_timeouts;
static clock_time_t uplink_last_recovery;
static uint8_t uplink_recovered_once;
static uint16_t uplink_recoveries;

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
#if OTA_SCHED_ALIGN_ORCHESTRA
/* Timeslot of a node's sender-based Orchestra unicast cell
 * (orchestra-rule-unicast-per-neighbor-rpl-storing.c:get_node_timeslot()). */
static uint16_t
orchestra_timeslot_of(const linkaddr_t *addr)
{
  return ORCHESTRA_LINKADDR_HASH(addr) % ORCHESTRA_UNICAST_PERIOD;
}
#endif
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
static uint8_t
image_complete(void)
{
  const ota_info_t *info = ota_get_info();
  return info != NULL && info->num_pages > 0 &&
         ota_pages_complete() >= info->num_pages;
}
/*---------------------------------------------------------------------------*/
/* Desired configuration derived from the current RPL state. */
struct sched_cfg {
  uint16_t tx_level;   /* OTA_SCHED_NONE: no TX cells */
  uint16_t tx_level2;  /* v3: previous advertised level still served */
  uint16_t rx_level;   /* OTA_SCHED_NONE: no RX cells */
  uint16_t rx_channel;
  linkaddr_t parent;   /* linkaddr_null: no preferred parent */
};

static void
compute_cfg(struct sched_cfg *cfg)
{
  rpl_dag_t *dag = rpl_get_any_dag();
  rpl_instance_t *instance;
  rpl_parent_t *parent;

  cfg->tx_level = OTA_SCHED_NONE;
  cfg->tx_level2 = OTA_SCHED_NONE;
  cfg->rx_level = OTA_SCHED_NONE;
  cfg->rx_channel = OTA_SCHED_NONE;
  linkaddr_copy(&cfg->parent, &linkaddr_null);

  /* Parent-loss / desync guard (v2): without TSCH association or an RPL DAG
   * every OTA cell is dead, so keep the OTA slotframe empty until the node
   * has re-joined. */
  if(!tsch_is_associated || dag == NULL || dag->instance == NULL ||
     dag->rank == RPL_INFINITE_RANK) {
    return;
  }
  instance = dag->instance;

  if(num_children > 0) {
    /* v3: the level children see in our DIOs; fall back to the live rank
     * only if no DIO has been sent yet. */
    if(adv_level != OTA_SCHED_NONE) {
      cfg->tx_level = adv_level;
      if(adv_prev_level != OTA_SCHED_NONE && adv_prev_level != adv_level &&
         (adv_dio_count < OTA_SCHED_PREV_LEVEL_DIOS ||
          clock_time() - adv_change_time < OTA_SCHED_PREV_LEVEL_HOLD)) {
        cfg->tx_level2 = adv_prev_level;
      }
    } else {
      cfg->tx_level = rank_to_level(dag->rank, instance);
    }
  }

  parent = dag->preferred_parent;
  if(parent != NULL && rpl_get_parent_lladdr(parent) != NULL) {
    linkaddr_copy(&cfg->parent, rpl_get_parent_lladdr(parent));
  }

  /* Early RX shutdown (v2): once every page is held and verified, stop
   * listening on the parent's OTA cells; own TX cells stay so the node keeps
   * serving its children until the global END. */
  if(image_complete()) {
    return;
  }

  if(parent != NULL && !linkaddr_cmp(&cfg->parent, &linkaddr_null)) {
    cfg->rx_level = rank_to_level(parent->rank, instance);
    if(cfg->rx_level != OTA_SCHED_NONE) {
      cfg->rx_channel = channel_offset_of(&cfg->parent);
    }
  }
}
/*---------------------------------------------------------------------------*/
/* Aligned mode: timeslots that carry this node's own Orchestra unicast cell
 * or the cell of its parent; the node must stay available there. */
static uint8_t
blocked_by_orchestra_self_or_parent(uint16_t ts, const struct sched_cfg *cfg)
{
#if OTA_SCHED_ALIGN_ORCHESTRA
  if(ts == orchestra_timeslot_of(&linkaddr_node_addr)) {
    return 1;
  }
  if(!linkaddr_cmp(&cfg->parent, &linkaddr_null) &&
     ts == orchestra_timeslot_of(&cfg->parent)) {
    return 1;
  }
#endif
  return 0;
}
/*---------------------------------------------------------------------------*/
/* Aligned mode: a parent must also keep listening in its children's
 * Orchestra cells (DAO, REQ, keep-alive towards us). */
static uint8_t
blocked_by_orchestra_child(uint16_t ts)
{
#if OTA_SCHED_ALIGN_ORCHESTRA
  uint8_t i;
  for(i = 0; i < num_children; i++) {
    if(ts == orchestra_timeslot_of(&children[i])) {
      return 1;
    }
  }
#endif
  return 0;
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
  /* In aligned mode the parent skips TX cells on its own/parent's/children's
   * Orchestra timeslots; the child mirrors the part it can know (its own and
   * its parent's Orchestra timeslots) to avoid useless idle listening. */
  if(cfg->rx_level != OTA_SCHED_NONE) {
    for(k = 0; k < OTA_SCHED_CELLS; k++) {
      ts = cell_timeslot(cfg->rx_level, k);
      if(blocked_by_orchestra_self_or_parent(ts, cfg)) {
        continue;
      }
      tsch_schedule_add_link(ota_sf, LINK_OPTION_RX, LINK_TYPE_NORMAL,
                             &tsch_broadcast_address, ts, cfg->rx_channel, 0);
    }
  }

  /* TX cells for the advertised level and, during a v3 level transition,
   * for the previous advertised level (index 2 * CELLS .. ). */
  for(k = 0; k < 2 * OTA_SCHED_CELLS; k++) {
    uint16_t level = k < OTA_SCHED_CELLS ? cfg->tx_level : cfg->tx_level2;
    if(level == OTA_SCHED_NONE) {
      continue;
    }
    {
      uint8_t conflict = 0;
      ts = cell_timeslot(level, k % OTA_SCHED_CELLS);
      if(tsch_schedule_get_link_by_offsets(ota_sf, ts, own_channel) != NULL) {
        continue; /* already installed for the other level */
      }
      if(cfg->rx_level != OTA_SCHED_NONE) {
        for(j = 0; j < OTA_SCHED_CELLS; j++) {
          if(cell_timeslot(cfg->rx_level, j) == ts) {
            conflict = 1;
            break;
          }
        }
      }
      if(conflict || blocked_by_orchestra_self_or_parent(ts, cfg) ||
         blocked_by_orchestra_child(ts)) {
        continue;
      }
      if(tsch_schedule_add_link(ota_sf,
                                LINK_OPTION_TX | (OTA_SCHED_SHARED_TX ? LINK_OPTION_SHARED : 0),
                                LINK_TYPE_NORMAL,
                                &tsch_broadcast_address, ts, own_channel, 0) != NULL) {
        num_tx_cells++;
      }
    }
  }

  tx_level = cfg->tx_level;
  tx_level2 = cfg->tx_level2;
  rx_level = cfg->rx_level;
  rx_channel = cfg->rx_channel;
  linkaddr_copy(&installed_parent, &cfg->parent);
  installed_children_gen = children_gen;

  LOG_INFO("schedule: children=%u tx_level=%u/%u tx_cells=%u ch=%u rx_level=%u rx_ch=%u\n",
           num_children,
           tx_level == OTA_SCHED_NONE ? 0 : tx_level,
           tx_level2 == OTA_SCHED_NONE ? 0 : tx_level2, num_tx_cells, own_channel,
           rx_level == OTA_SCHED_NONE ? 0 : rx_level,
           rx_channel == OTA_SCHED_NONE ? 0 : rx_channel);
}
/*---------------------------------------------------------------------------*/
/* Uplink watchdog (v2).
 *
 * Orchestra sender-based storing mode: a child transmits to its parent in
 * the child's own unicast timeslot once the parent has MAC-ACKed a DAO
 * (orchestra_parent_knows_us = 1), and the parent listens there only while
 * it holds a route via the child (child_added). Under OTA load, DAO refreshes
 * can be lost and the parent's route expires: the parent removes its RX cell
 * but the child keeps transmitting there, so its REQs, DAOs and keep-alives
 * are never heard and the subtree stalls permanently. When OTA requests keep
 * timing out without page progress, clear orchestra_parent_knows_us so
 * Orchestra sends to the parent via the shared common slot again, and
 * schedule a DAO so the parent re-installs the route and the RX cell. */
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
  rpl_dag_t *dag;

  if(!sched_active || ota_sf == NULL) {
    return;
  }

  dag = rpl_get_any_dag();
  uplink_watchdog(dag);

  compute_cfg(&cfg);

  /* v3: Orchestra clears orchestra_parent_knows_us only on a TSCH
   * time-source change; if that callback was skipped (e.g. TSCH was locked),
   * the flag may still refer to a previous parent. Re-learn it via a DAO
   * sent in the common slot. */
  if(orchestra_parent_knows_us && dag != NULL && dag->instance != NULL &&
     !linkaddr_cmp(&cfg.parent, &linkaddr_null) &&
     !linkaddr_cmp(&cfg.parent, &orchestra_parent_linkaddr)) {
    LOG_INFO("Orchestra parent differs from RPL parent: re-sending DAO\n");
    orchestra_parent_knows_us = 0;
    rpl_schedule_dao_immediately(dag->instance);
  }

  if(cfg.tx_level != tx_level || cfg.tx_level2 != tx_level2 ||
     cfg.rx_level != rx_level ||
     (OTA_SCHED_ALIGN_ORCHESTRA &&
      (children_gen != installed_children_gen ||
       !linkaddr_cmp(&cfg.parent, &installed_parent))) ||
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
  tx_level = tx_level2 = rx_level = rx_channel = OTA_SCHED_NONE;
  tsch_set_eb_period(OTA_SCHED_EB_PERIOD);
  num_tx_cells = 0;
  uplink_base_pages = ota_pages_complete();
  uplink_base_timeouts = ota_get_stats() != NULL ? ota_get_stats()->timeouts : 0;
  uplink_recovered_once = 0;
  uplink_recoveries = 0;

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
  tsch_set_eb_period(TSCH_EB_PERIOD);
  num_tx_cells = 0;
  tx_level = tx_level2 = rx_level = rx_channel = OTA_SCHED_NONE;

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
rule_new_time_source(const struct tsch_neighbor *old, const struct tsch_neighbor *new)
{
  /* Time source lost or changed (e.g. TSCH desync or parent switch):
   * re-evaluate the OTA cells now instead of at the next periodic refresh. */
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
    children_gen++;
  }
}
/*---------------------------------------------------------------------------*/
static void
rule_child_removed(const linkaddr_t *addr)
{
  int i = addr != NULL ? child_index(addr) : -1;
  if(i >= 0) {
    children_gen++;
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

  if(packetbuf_attr(PACKETBUF_ATTR_FRAME_TYPE) != FRAME802154_DATAFRAME) {
    return 0;
  }
  dest = packetbuf_addr(PACKETBUF_ADDR_RECEIVER);

  /* v3: remember the rank carried by each multicast DIO. dio_output() builds
   * the DIO from dag->rank and queues it synchronously, so dag->rank here is
   * the advertised value. Never claims the packet. */
  if(packetbuf_attr(PACKETBUF_ATTR_NETWORK_ID) == UIP_PROTO_ICMP6 &&
     packetbuf_attr(PACKETBUF_ATTR_CHANNEL) == (ICMP6_RPL << 8 | RPL_CODE_DIO) &&
     (dest == NULL || linkaddr_cmp(dest, &linkaddr_null))) {
    rpl_dag_t *dag = rpl_get_any_dag();
    if(dag != NULL) {
      uint16_t level = rank_to_level(dag->rank, dag->instance);
      if(level != adv_level) {
        adv_prev_level = adv_level;
        adv_level = level;
        adv_dio_count = 1;
        adv_change_time = clock_time();
      } else if(adv_dio_count < 255) {
        adv_dio_count++;
      }
    }
    return 0;
  }

  if(!sched_active || ota_sf == NULL || num_tx_cells == 0) {
    return 0;
  }
  /* Link-local OTA UDP only (sicslowpan sets these attributes because
   * Orchestra registers a netstack sniffer). Routed DONE/DONE_ACK carry an
   * RPL hop-by-hop option and therefore stay on the Orchestra schedule. */
  if(packetbuf_attr(PACKETBUF_ATTR_NETWORK_ID) != UIP_PROTO_UDP ||
     packetbuf_attr(PACKETBUF_ATTR_CHANNEL) != UIP_HTONS(OTA_UDP_PORT)) {
    return 0;
  }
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
