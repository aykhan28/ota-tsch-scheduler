/*
 * OTA-aware TSCH scheduler, v8: Orchestra-aligned, zero-RX-preemption,
 * Orchestra-orthogonal dual OTA channel, ID-spread OTA cells, OTA traffic
 * confined to tree edges.
 *
 * v8 (Phase 9) change against v7: while the scheduler is active the OTA
 * client never falls back to a non-parent neighbour as page source
 * (ota_sched_alt_source_allowed() returns 0). A radio-medium trace of v7
 * (300-650 s) showed that 86 % of the lost uplink frames of nodes 41, 44
 * and 5 collided with OTA frames on the shared Orchestra common cell, and
 * that 92 % of the OTA requests there went to non-parent neighbours: the
 * client switches source after OTA_STALL_LIMIT NOTREADY replies, which are
 * normal in a pipelined tree, and every such request, its NOTREADY / DATA
 * replies and the requests of parentless nodes go through the common cell
 * (1 slot in 31) together with DIOs, DAOs and keep-alives. Parent-child OTA
 * traffic already has the OTA slotframe (DATA, NOTREADY) and the child's
 * Orchestra unicast cell (REQ); in that trace OTA requests on Orchestra
 * unicast cells caused 6 of 1081 losses, so they are left there.
 *
 * v7 (Phase 8) changes against v6:
 * - Two OTA channel offsets instead of one: a parent sends all its OTA frames
 *   on ota_ch(parent) = parent_id & 1, and its children receive on the same
 *   offset. Offset 0 is Orchestra's common-cell offset (used only when
 *   ASN % 31 == 0, where the common cell wins over every OTA cell), offset 1
 *   is the EB offset (an EB link has the lowest handle and wins over an OTA
 *   TX cell on the sending node; it carries at most one EB per 397 slots per
 *   node). Both stay outside the Orchestra unicast offsets 2..15, and parents
 *   of different ID parity no longer collide with each other. v6 put every
 *   OTA flow on offset 0, and co-located parents with the same timeslot
 *   starved each other's children (hidden terminals).
 * - Candidate permutation cand(id, j) = (7 id + 5 j) % 17: parents with
 *   consecutive IDs start 7 slots apart instead of 3.
 *
 * v6 (Phase 7) changes against v5:
 * - Every OTA cell, TX and RX, used one fixed channel offset (v7: see ota_ch()),
 *   by default ORCHESTRA_DEFAULT_COMMON_CHANNEL_OFFSET (0). Orchestra uses
 *   offset 1 for EBs, 2..15 for unicast and offset 0 only in the common cell
 *   (timeslot 0 of the 31-slot common slotframe, i.e. ASN % 31 == 0). In those
 *   ASNs the common cell (TX|RX, lower handle) wins over every OTA cell on
 *   every node, so no OTA frame is ever sent there. OTA frames therefore never
 *   share a physical channel with any Orchestra frame, whatever the topology.
 *   v5 sent OTA frames on the child's Orchestra offset; a parent 64.5 m from
 *   an unrelated node (inside its interference range, outside its
 *   transmission range, so not a neighbour) then hit that node's Orchestra
 *   RX cell for a child's uplink on the same (timeslot, offset) and detached
 *   a whole subtree (docs/notes/phase7-ota-sched-tsch-v6.md).
 * - Because the child no longer receives OTA frames on its own Orchestra
 *   offset, a frame must not be sent in a slot in which the child is busy in
 *   one of its own Orchestra cells. Per child the parent keeps a busy mask:
 *   the child's own Orchestra slot and the Orchestra slots of every
 *   descendant routed through it (storing-mode route table; a superset of
 *   the child's children). A frame to the child is bound to an OTA TX cell
 *   outside that mask, or stays on Orchestra if there is none.
 *
 * Between ANNOUNCE(UPDATE) and ANNOUNCE(END) a dedicated OTA slotframe
 * (handle 10) is added on top of the unmodified Orchestra schedule.
 * Link-local OTA UDP frames from a parent to one of its RPL children are
 * steered into it by an Orchestra rule; all other traffic stays on
 * Orchestra.
 *
 * Why alignment: when links of different slotframes overlap, TSCH always
 * selects a link with the TX option over an RX-only link; the slotframe
 * handle only breaks ties between links with the same TX flag
 * (tsch_schedule_get_next_active_link()). An OTA TX cell with a queued chunk
 * therefore preempts any Orchestra RX cell it overlaps, whatever its handle.
 * v1-v4 used slotframe lengths coprime to Orchestra's, so OTA TX cells
 * periodically overlapped the parent's Orchestra unicast RX cell and its
 * children's DAOs / requests / keep-alives were lost (ETX inflation, DODAG
 * collapse).
 *
 * v5 uses length ORCHESTRA_UNICAST_PERIOD (17). Both slotframes then map an
 * ASN to the same timeslot, so the Orchestra unicast cells are stationary in
 * the OTA slotframe and can be avoided. This project builds Orchestra
 * sender-based (ota-sim/Makefile: ORCHESTRA_CONF_UNICAST_SENDER_BASED=1):
 * a node transmits in its own slot
 *   orch_ts(a) = ORCHESTRA_LINKADDR_HASH(a) % ORCHESTRA_UNICAST_PERIOD
 * and listens in the slots of its parent and of each of its children
 * (orchestra-rule-unicast-per-neighbor-rpl-storing.c).
 *
 * Orchestra unicast slots of a node: own orch_ts (TX), parent's and every
 * known child's orch_ts (RX). No OTA cell, TX or RX, is ever placed on them:
 * an OTA TX cell there would preempt Orchestra RX (parent / child control
 * traffic) or never win against the Orchestra TX cell, and an OTA RX cell
 * there would always lose to the Orchestra cell. OTA TX cells also avoid the
 * node's own OTA RX cells.
 *
 * Cell selection depends only on node IDs, never on RPL rank. Each node has
 * a candidate permutation of the 17 timeslots, cand(id, j) = (7 id + 5 j) % 17
 * (v5/v6: (3 id + 7 j) % 17).
 * A parent picks its TX cells among the first OTA_SCHED_RX_WINDOW candidates
 * that are not forbidden. A child cannot know its parent's whole forbidden
 * set (grandparent, siblings), so it listens on every slot of that window
 * except its own Orchestra slots.
 *
 * Receiver channel in v5 (replaced in v6, see above): every OTA frame was sent
 * on the receiving child's
 * Orchestra unicast channel offset (get_node_channel_offset(child), set per
 * packet through the link selector), and the child's OTA RX cells use that
 * same offset. In sender-based Orchestra the child receives all of its
 * unicast on this offset, so it also hears its parent in a window slot where
 * its own Orchestra RX cell (for one of its children, unknown to the parent)
 * wins over the OTA RX cell. A first v5 draft used per-parent OTA channels:
 * the parent then sent in slots in which some children listened on another
 * channel; the failed attempts on the shared TX cells put those children in
 * TSCH backoff and blocked their queue head, OTA requests timed out network
 * wide, and test-small.csc needed 4038 s instead of 135 s.
 *
 * If no candidate is free, the parent installs no TX cell and its OTA
 * frames stay on the Orchestra unicast cells.
 *
 * Safeguards kept from v2/v4: early RX shutdown once the image is verified,
 * parent-loss guard (no association / DAG / preferred parent -> empty
 * slotframe), slotframe removal at ANNOUNCE(END). The v2 uplink watchdog is
 * compiled out unless OTA_ENABLE_UPLINK_WATCHDOG is set (Phase 6 ablation).
 *
 * Residual overlap: the EB (397) and common (31) slotframes are not aligned.
 * The common cell has the TX option and a lower handle, so it wins over OTA
 * TX; the RX cell for the time source's EB can still be preempted (at most
 * K/17 of its occurrences). No RPL or TSCH control-plane parameter is changed.
 */
#include "contiki.h"
#include "ota.h"
#include "ota-sched.h"
#include "net/packetbuf.h"
#include "net/linkaddr.h"
#include "net/mac/tsch/tsch.h"
#include "net/mac/framer/frame802154.h"
#include "net/ipv6/uip.h"
#include "net/ipv6/uip-ds6.h"
#include "net/ipv6/uip-ds6-route.h"
#include "net/ipv6/uip-ds6-nbr.h"
#include "net/routing/rpl-classic/rpl.h"
#include "net/routing/rpl-classic/rpl-private.h"
#include "orchestra.h"
#include "sys/ctimer.h"
#include "sys/log.h"
#include "net/link-stats.h"
#include "net/mac/tsch/tsch-queue.h"
#include <stdio.h>

#define LOG_MODULE "OTA-SCHED"
#define LOG_LEVEL LOG_LEVEL_INFO

/*---------------------------------------------------------------------------*/
/* Configuration                                                             */
#ifdef OTA_SCHED_CONF_SF_HANDLE
#define OTA_SCHED_SF_HANDLE OTA_SCHED_CONF_SF_HANDLE
#else
#define OTA_SCHED_SF_HANDLE 10
#endif

#if !ORCHESTRA_UNICAST_SENDER_BASED
#error "ota-sched-tsch v5 assumes sender-based Orchestra unicast cells"
#endif
#define OTA_SCHED_SF_LEN ORCHESTRA_UNICAST_PERIOD
#if OTA_SCHED_SF_LEN > 32
#error "OTA slotframe masks are 32 bit"
#endif

#define OTA_SCHED_TS_STRIDE   7
#define OTA_SCHED_CAND_STRIDE 5  /* coprime to 17: cand(id, .) is a permutation */

/* Candidate window shared by parent (TX choice) and child (RX cells). */
#ifdef OTA_SCHED_CONF_RX_WINDOW
#define OTA_SCHED_RX_WINDOW OTA_SCHED_CONF_RX_WINDOW
#else
#define OTA_SCHED_RX_WINDOW 6
#endif

/* Number of TX cells of every node with at least one child. */
#ifdef OTA_SCHED_CONF_MAX_TX
#define OTA_SCHED_MAX_TX OTA_SCHED_CONF_MAX_TX
#else
#define OTA_SCHED_MAX_TX 2
#endif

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

/* Uplink watchdog (v2-v5). Disabled by default since Phase 6: it clears
 * orchestra_parent_knows_us and thereby moves all child-to-parent unicast
 * onto the shared common slot. Build with -DOTA_ENABLE_UPLINK_WATCHDOG=1 to
 * restore the v5 behaviour. */
#ifndef OTA_ENABLE_UPLINK_WATCHDOG
#define OTA_ENABLE_UPLINK_WATCHDOG 0
#endif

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

/* Phase 6 diagnostics: every OTA_SCHED_DIAG_PERIOD refreshes, log the link
 * statistics towards the RPL preferred parent (child side) and the Orchestra
 * child list (parent side, i.e. whose unicast slots this node listens to).
 * Read-only: no schedule or routing state is changed. */
#ifdef OTA_SCHED_CONF_DIAG
#define OTA_SCHED_DIAG OTA_SCHED_CONF_DIAG
#else
#define OTA_SCHED_DIAG 0
#endif
#define OTA_SCHED_DIAG_PERIOD 15 /* refresh periods (2 s each) */

/* OTA channel offsets (v7): the common-cell and the EB offset, both outside
 * the Orchestra unicast range. OTA_SCHED_CONF_CH forces one offset (v6). */
#if ORCHESTRA_DEFAULT_COMMON_CHANNEL_OFFSET != 0 || \
    ORCHESTRA_EB_MIN_CHANNEL_OFFSET != 1 || ORCHESTRA_EB_MAX_CHANNEL_OFFSET != 1
/* (The unicast range starts at 2 by default; it uses sizeof() and cannot be
 * checked by the preprocessor.) */
#error "OTA channel offsets 0/1 require the default Orchestra channel layout"
#endif

#define OTA_SCHED_NONE 0xffff

/* v10 (ota-sched-v10-v8.c includes this file with OTA_V8_HOOKS=1): the v10
 * scheduler decides per link whether the dedicated cells below are used.
 * Without OTA_V8_HOOKS this file builds the unchanged v8 scheduler. */
#if OTA_V8_HOOKS
uint8_t ota_v8_rx_allowed(uint16_t parent_id);
uint8_t ota_v8_tx_allowed(void);
uint8_t ota_v8_child_allowed(const linkaddr_t *child);
#define V8_RX_ALLOWED(p)    ota_v8_rx_allowed(p)
#define V8_TX_ALLOWED()     ota_v8_tx_allowed()
#define V8_CHILD_ALLOWED(c) ota_v8_child_allowed(c)
/* v10 part "RX window" (from v9a): with the gate on, the RX cells for the
 * parent are installed only while the OTA client has a request outstanding. */
uint8_t ota_v8_rxw_gate(void);
static uint8_t rxw_on;
#define V8_RXW_OPEN()       (!ota_v8_rxw_gate() || rxw_on)
#else
#define V8_RX_ALLOWED(p)    1
#define V8_TX_ALLOWED()     1
#define V8_CHILD_ALLOWED(c) 1
#define V8_RXW_OPEN()       1
#endif

/*---------------------------------------------------------------------------*/
static struct tsch_slotframe *ota_sf;
static uint8_t sched_active;
static struct ctimer refresh_timer;

/* RPL children reported by Orchestra (storing mode). */
static linkaddr_t children[OTA_SCHED_MAX_CHILDREN];
/* Per child: timeslots in which it is busy in its own Orchestra cells. */
static uint32_t child_busy[OTA_SCHED_MAX_CHILDREN];
static uint8_t num_children;

/* Desired / installed configuration: bitmasks over OTA timeslots. */
struct sched_cfg {
  uint32_t tx_mask;    /* own TX cells */
  uint32_t rx_mask;    /* RX cells for the preferred parent */
  uint32_t orch_mask;  /* Orchestra unicast slots (own, parent, children) */
  uint16_t parent_id;  /* OTA_SCHED_NONE: no parent */
  uint8_t tx_wanted;   /* K */
};
static struct sched_cfg installed = { 0, 0, 0, OTA_SCHED_NONE, 0 };

#if OTA_ENABLE_UPLINK_WATCHDOG
static uint16_t uplink_base_pages;
static uint16_t uplink_base_timeouts;
static clock_time_t uplink_last_recovery;
static uint8_t uplink_recovered_once;
static uint16_t uplink_recoveries;
#endif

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
/* OTA channel offset used by a parent for all its OTA frames (v7). */
static uint16_t
ota_ch(uint16_t parent_id)
{
#ifdef OTA_SCHED_CONF_CH
  (void)parent_id;
  return OTA_SCHED_CONF_CH;
#else
  return parent_id & 1;
#endif
}
/*---------------------------------------------------------------------------*/
/* Orchestra unicast slot of a node
 * (orchestra-rule-unicast-per-neighbor-rpl-storing.c:get_node_timeslot()). */
static uint16_t
orch_ts(const linkaddr_t *addr)
{
  return ORCHESTRA_LINKADDR_HASH(addr) % ORCHESTRA_UNICAST_PERIOD;
}
/*---------------------------------------------------------------------------*/
static uint16_t
cand_ts(uint16_t id, uint8_t j)
{
  return (uint16_t)(((uint32_t)id * OTA_SCHED_TS_STRIDE +
                     (uint32_t)j * OTA_SCHED_CAND_STRIDE) % OTA_SCHED_SF_LEN);
}
/*---------------------------------------------------------------------------*/
/* Orchestra unicast channel offset of a node: in sender-based mode the node
 * receives all of its unicast on it
 * (orchestra-rule-unicast-per-neighbor-rpl-storing.c:get_node_channel_offset()). */
static uint16_t
orch_ch(const linkaddr_t *addr)
{
  return ORCHESTRA_LINKADDR_HASH(addr) %
         (ORCHESTRA_UNICAST_MAX_CHANNEL_OFFSET - ORCHESTRA_UNICAST_MIN_CHANNEL_OFFSET + 1) +
         ORCHESTRA_UNICAST_MIN_CHANNEL_OFFSET;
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
/* Recomputes child_busy[]: the child's own Orchestra TX slot plus the
 * Orchestra TX slots of every route destination whose next hop is the child
 * (the child receives their uplink in those slots on its own offset). */
static void
update_child_busy(void)
{
  uip_ds6_route_t *r;
  uint8_t i;

  for(i = 0; i < num_children; i++) {
    child_busy[i] = (uint32_t)1 << orch_ts(&children[i]);
  }
  for(r = uip_ds6_route_head(); r != NULL; r = uip_ds6_route_next(r)) {
    const uip_ipaddr_t *nh = uip_ds6_route_nexthop(r);
    const uip_lladdr_t *nh_ll = nh != NULL ? uip_ds6_nbr_lladdr_from_ipaddr(nh) : NULL;
    uip_lladdr_t dest_ll;
    int c;

    if(nh_ll == NULL) {
      continue;
    }
    c = child_index((const linkaddr_t *)nh_ll);
    if(c < 0) {
      continue;
    }
    uip_ds6_set_lladdr_from_iid(&dest_ll, &r->ipaddr);
    child_busy[c] |= (uint32_t)1 << orch_ts((const linkaddr_t *)&dest_ll);
  }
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
static void
compute_cfg(struct sched_cfg *cfg)
{
  rpl_dag_t *dag = rpl_get_any_dag();
  const linkaddr_t *parent_addr = NULL;
  uint16_t own_id = node_id_of(&linkaddr_node_addr);
  uint32_t forbidden;
  uint8_t i, j, n;

  cfg->tx_mask = 0;
  cfg->rx_mask = 0;
  cfg->orch_mask = (uint32_t)1 << orch_ts(&linkaddr_node_addr);
  cfg->parent_id = OTA_SCHED_NONE;
  cfg->tx_wanted = 0;

  /* Parent-loss guard: without TSCH association, a DAG or (non-root) a
   * preferred parent every OTA cell is stale; keep the slotframe empty. */
  if(!tsch_is_associated || dag == NULL || dag->instance == NULL ||
     dag->rank == RPL_INFINITE_RANK) {
    return;
  }
  if(dag->rank != ROOT_RANK(dag->instance)) {
    if(dag->preferred_parent == NULL) {
      return;
    }
    parent_addr = rpl_get_parent_lladdr(dag->preferred_parent);
    if(parent_addr == NULL || linkaddr_cmp(parent_addr, &linkaddr_null)) {
      return;
    }
  }

  if(parent_addr != NULL) {
    cfg->orch_mask |= (uint32_t)1 << orch_ts(parent_addr);
  }
  for(i = 0; i < num_children; i++) {
    cfg->orch_mask |= (uint32_t)1 << orch_ts(&children[i]);
  }

  /* RX cells: the parent's candidate window minus the own Orchestra unicast
   * slots. Early RX shutdown once the image is verified. */
  if(parent_addr != NULL && !image_complete() &&
     V8_RX_ALLOWED(node_id_of(parent_addr)) && V8_RXW_OPEN()) {
    cfg->parent_id = node_id_of(parent_addr);
    for(j = 0; j < OTA_SCHED_RX_WINDOW; j++) {
      uint16_t ts = cand_ts(cfg->parent_id, j);
      if(!(cfg->orch_mask & ((uint32_t)1 << ts))) {
        cfg->rx_mask |= (uint32_t)1 << ts;
      }
    }
  }

  /* TX cells: first K free candidates of the own window. */
  if(num_children == 0 || !V8_TX_ALLOWED()) {
    return;
  }
  cfg->tx_wanted = OTA_SCHED_MAX_TX;
  forbidden = cfg->rx_mask | cfg->orch_mask;
  n = 0;
  for(j = 0; j < OTA_SCHED_RX_WINDOW && n < cfg->tx_wanted; j++) {
    uint16_t ts = cand_ts(own_id, j);
    if(!(forbidden & ((uint32_t)1 << ts))) {
      cfg->tx_mask |= (uint32_t)1 << ts;
      n++;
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
/* Appends " ts" for every timeslot in mask to buf. */
static void
format_cells(char *buf, size_t len, uint32_t mask)
{
  uint16_t ts;
  size_t pos = 0;
  buf[0] = '\0';
  for(ts = 0; ts < OTA_SCHED_SF_LEN && pos < len; ts++) {
    if(mask & ((uint32_t)1 << ts)) {
      int w = snprintf(buf + pos, len - pos, " %u", ts);
      if(w < 0) {
        break;
      }
      pos += (size_t)w;
    }
  }
}
/*---------------------------------------------------------------------------*/
static void
install_cfg(const struct sched_cfg *cfg)
{
  uint16_t own_ch = orch_ch(&linkaddr_node_addr);
  uint32_t tx_ok = 0;
  uint32_t uncovered = 0;
  uint8_t i;
  uint16_t ts;
  char tx_buf[48];
  char rx_buf[64];

  remove_all_links();

  for(ts = 0; ts < OTA_SCHED_SF_LEN; ts++) {
    if(cfg->rx_mask & ((uint32_t)1 << ts)) {
      tsch_schedule_add_link(ota_sf, LINK_OPTION_RX, LINK_TYPE_NORMAL,
                             &tsch_broadcast_address, ts, ota_ch(cfg->parent_id), 0);
    }
    if(cfg->tx_mask & ((uint32_t)1 << ts)) {
      if(tsch_schedule_add_link(ota_sf,
                                LINK_OPTION_TX | (OTA_SCHED_SHARED_TX ? LINK_OPTION_SHARED : 0),
                                LINK_TYPE_NORMAL, &tsch_broadcast_address,
                                ts, ota_ch(node_id_of(&linkaddr_node_addr)), 0) != NULL) {
        tx_ok |= (uint32_t)1 << ts;
      }
    }
  }

  installed = *cfg;
  installed.tx_mask = tx_ok;

  /* Children without any usable OTA TX cell stay on Orchestra unicast. */
  update_child_busy();
  for(i = 0; i < num_children; i++) {
    if(tx_ok != 0 && (tx_ok & ~child_busy[i]) == 0) {
      uncovered++;
    }
  }

  format_cells(tx_buf, sizeof(tx_buf), installed.tx_mask);
  format_cells(rx_buf, sizeof(rx_buf), installed.rx_mask);
  /* orch_hit must always be 0: no OTA cell on an Orchestra unicast slot. */
  LOG_INFO("schedule: own_ts=%u rx_ch=%u ota_ch=%u/%u orch=0x%05lx orch_hit=%u children=%u uncovered=%lu tx=%u/%u [%s ] rx_parent=%u [%s ]\n",
           orch_ts(&linkaddr_node_addr), own_ch,
           ota_ch(node_id_of(&linkaddr_node_addr)),
           installed.parent_id == OTA_SCHED_NONE ? 0 : ota_ch(installed.parent_id),
           (unsigned long)installed.orch_mask,
           (unsigned)__builtin_popcount((installed.tx_mask | installed.rx_mask) &
                                        installed.orch_mask),
           num_children, (unsigned long)uncovered, (unsigned)__builtin_popcount(installed.tx_mask),
           installed.tx_wanted, tx_buf,
           installed.parent_id == OTA_SCHED_NONE ? 0 : installed.parent_id,
           rx_buf);
}
/*---------------------------------------------------------------------------*/
#if OTA_ENABLE_UPLINK_WATCHDOG
/* Uplink watchdog (from v2). In sender-based storing mode a child sends to
 * its parent in the child's own unicast cell once the parent has MAC-ACKed
 * a DAO (orchestra_parent_knows_us), and the parent listens there only while
 * it holds a route via the child. A lost DAO refresh can leave the child
 * transmitting into a cell nobody listens to. When OTA requests keep timing
 * out without page progress, fall back to the common slot and send a DAO. */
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
#endif /* OTA_ENABLE_UPLINK_WATCHDOG */
/*---------------------------------------------------------------------------*/
#if OTA_SCHED_DIAG
static void
diag_log(rpl_dag_t *dag)
{
  static uint8_t diag_tick;
  char buf[6 * OTA_SCHED_MAX_CHILDREN + 1];
  size_t off = 0;
  uint8_t i;
  const linkaddr_t *paddr = NULL;
  const struct link_stats *ls = NULL;
  struct tsch_neighbor *n = NULL;

  if(++diag_tick < OTA_SCHED_DIAG_PERIOD) {
    return;
  }
  diag_tick = 0;
  buf[0] = '\0';
  for(i = 0; i < num_children && off < sizeof(buf) - 1; i++) {
    int w = snprintf(buf + off, sizeof(buf) - off, " %u", node_id_of(&children[i]));
    if(w < 0) {
      break;
    }
    off += (size_t)w;
  }
  if(dag != NULL && dag->preferred_parent != NULL) {
    paddr = rpl_get_parent_lladdr(dag->preferred_parent);
  }
  if(paddr != NULL) {
    ls = link_stats_from_lladdr(paddr);
    n = tsch_queue_get_nbr(paddr);
  }
  LOG_INFO("DIAG par=%u etx=%u fresh=%u rssi=%d q=%d knows_us=%d pages=%u orch_children=[%s ]\n",
           paddr != NULL ? node_id_of(paddr) : 0,
           ls != NULL ? ls->etx : 0,
           ls != NULL ? ls->freshness : 0,
           ls != NULL ? ls->rssi : 0,
           n != NULL ? tsch_queue_nbr_packet_count(n) : -1,
           orchestra_parent_knows_us,
           ota_pages_complete(), buf);
}
#endif /* OTA_SCHED_DIAG */
/*---------------------------------------------------------------------------*/
static void
refresh(void)
{
  struct sched_cfg cfg;

  if(!sched_active || ota_sf == NULL) {
    return;
  }
#if OTA_ENABLE_UPLINK_WATCHDOG
  uplink_watchdog(rpl_get_any_dag());
#endif
#if OTA_SCHED_DIAG
  diag_log(rpl_get_any_dag());
#endif
  update_child_busy();

  compute_cfg(&cfg);
  if(cfg.tx_mask != installed.tx_mask || cfg.rx_mask != installed.rx_mask ||
     cfg.parent_id != installed.parent_id || cfg.orch_mask != installed.orch_mask ||
     cfg.tx_wanted != installed.tx_wanted) {
    install_cfg(&cfg);
  }
}
#if OTA_V8_HOOKS
/* v10: a link changed between shared and dedicated cells; re-evaluate now. */
void
ota_v8_refresh(void)
{
  refresh();
}
/*---------------------------------------------------------------------------*/
static struct ctimer rxw_timer;
static void
rxw_cb(void *ptr)
{
  refresh();
}
void
ota_v8_rx_window(uint8_t on)
{
  on = on ? 1 : 0;
  if(rxw_on == on) {
    return;
  }
  rxw_on = on;
  /* Deferred (as v9a): a close immediately followed by an open (next page)
   * installs nothing. */
  ctimer_set(&rxw_timer, 1, rxw_cb, NULL);
}
#endif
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
static void
reset_installed(void)
{
  installed.tx_mask = 0;
  installed.rx_mask = 0;
  installed.orch_mask = 0;
  installed.parent_id = OTA_SCHED_NONE;
  installed.tx_wanted = 0;
}
/*---------------------------------------------------------------------------*/
/* Scheduler hooks (strong definitions)                                      */
void
ota_sched_update_begin(const ota_info_t *info)
{
  uint16_t own_id = node_id_of(&linkaddr_node_addr);
  uint32_t window = 0;
  char buf[64];
  uint8_t j;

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
  reset_installed();
#if OTA_ENABLE_UPLINK_WATCHDOG
  uplink_base_pages = ota_pages_complete();
  uplink_base_timeouts = ota_get_stats() != NULL ? ota_get_stats()->timeouts : 0;
  uplink_recovered_once = 0;
  uplink_recoveries = 0;
#endif

  for(j = 0; j < OTA_SCHED_RX_WINDOW; j++) {
    window |= (uint32_t)1 << cand_ts(own_id, j);
  }
  format_cells(buf, sizeof(buf), window);
  LOG_INFO("enter update mode (v%u, %u pages): OTA slotframe handle %u len %u aligned to Orchestra unicast, own_ts=%u rx_ch=%u window [%s ]\n",
           info->version, info->num_pages, OTA_SCHED_SF_HANDLE, OTA_SCHED_SF_LEN,
           orch_ts(&linkaddr_node_addr), orch_ch(&linkaddr_node_addr), buf);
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
  reset_installed();

  LOG_INFO("leave update mode (v%u, image %s): Orchestra schedule restored\n",
           info->version, image_ok ? "ok" : "MISSING");
}
/*---------------------------------------------------------------------------*/
/* v8: no alternative (non-parent) OTA source while the OTA schedule is
 * installed. OTA_SCHED_CONF_ALT_SOURCE=1 restores the v7 client behaviour. */
#ifndef OTA_SCHED_CONF_ALT_SOURCE
#define OTA_SCHED_CONF_ALT_SOURCE 0
#endif
uint8_t
ota_sched_alt_source_allowed(void)
{
  return OTA_SCHED_CONF_ALT_SOURCE || !sched_active;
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
    child_busy[num_children] = (uint32_t)1 << orch_ts(addr);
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
      child_busy[i] = child_busy[num_children];
    }
  }
}
/*---------------------------------------------------------------------------*/
static int
rule_select_packet(uint16_t *slotframe, uint16_t *timeslot, uint16_t *channel_offset)
{
  const linkaddr_t *dest;
  uint32_t allowed;
  int ci;

  if(!sched_active || ota_sf == NULL || installed.tx_mask == 0) {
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
  if(dest == NULL || linkaddr_cmp(dest, &linkaddr_null)) {
    return 0;
  }
  ci = child_index(dest);
  if(ci < 0 || !V8_CHILD_ALLOWED(dest)) {
    return 0;
  }
  /* Only OTA TX cells in which the child listens on our OTA offset. */
  allowed = installed.tx_mask & ~child_busy[ci];
  if(allowed == 0) {
    return 0; /* stays on the Orchestra unicast cells */
  }
  if(slotframe != NULL) {
    *slotframe = OTA_SCHED_SF_HANDLE;
  }
  if(timeslot != NULL) {
    /* Any OTA TX cell if all are usable, otherwise the first usable one. */
    *timeslot = allowed == installed.tx_mask ? 0xffff : (uint16_t)__builtin_ctzl(allowed);
  }
  if(channel_offset != NULL) {
    *channel_offset = ota_ch(node_id_of(&linkaddr_node_addr));
  }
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
