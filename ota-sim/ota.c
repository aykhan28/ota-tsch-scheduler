/*
 * OTA firmware dissemination over RPL/TSCH (simulation, phase 1).
 * See ota.h for the protocol overview.
 */
#include "contiki.h"
#include "ota.h"
#include "ota-image.h"
#include "ota-sched.h"
#include "net/routing/routing.h"
#if ROUTING_CONF_RPL_CLASSIC
#include "net/routing/rpl-classic/rpl.h"
#elif ROUTING_CONF_RPL_LITE
#include "net/routing/rpl-lite/rpl.h"
#endif
#include "net/ipv6/simple-udp.h"
#include "net/ipv6/uip-ds6.h"
#include "net/ipv6/uip-ds6-route.h"
#include "net/queuebuf.h"
#include "net/ipv6/uip-ds6-nbr.h"
#if MAC_CONF_WITH_TSCH
#include "net/mac/tsch/tsch.h"
#endif
#include "lib/trickle-timer.h"
#include "lib/random.h"
#include "sys/node-id.h"
#include "sys/energest.h"
#include "dev/serial-line.h"
#include "sys/log.h"
#include <string.h>
#include <stdlib.h>

#define LOG_MODULE "OTA"
#define LOG_LEVEL LOG_LEVEL_INFO

#if OTA_CHUNKS_PER_PAGE > 31
#error "OTA_CHUNKS_PER_PAGE must be <= 31 (32-bit request mask incl. parity)"
#endif

#define PARITY_IDX   OTA_CHUNKS_PER_PAGE
#define PARITY_BIT   ((uint32_t)1 << PARITY_IDX)
#define DATA_MASK(n) ((uint32_t)((n) >= 32 ? 0xffffffffUL : (((uint32_t)1 << (n)) - 1)))

/*---------------------------------------------------------------------------*/
PROCESS(ota_client_process, "OTA client");
PROCESS(ota_server_process, "OTA server");
PROCESS(ota_root_process, "OTA root");

static struct simple_udp_connection udp_conn;
static struct trickle_timer tt;
static uint8_t is_root;

static ota_info_t info;       /* current announcement */
static ota_stats_t stats;
static uint8_t update_active; /* between UPDATE and END */

/* Receiver state */
static uint16_t pages_done;   /* pages verified, served to children */
static uint16_t rx_page;      /* page being received */
static uint32_t rx_mask;      /* chunks of rx_page received (incl. parity) */
static uint16_t rx_page_crc;
static uint8_t rx_parity[OTA_CHUNK_SIZE];
static uint8_t image_ok;
static clock_time_t last_rx;
static clock_time_t t_begin;
static uint32_t elapsed_ms;
static process_event_t ev_start, ev_progress, ev_notready, ev_stop;
#if OTA_TRICKLE_HAVE
static process_event_t ev_have;
static struct trickle_timer tt_have;
static uint16_t have_wait_page = 0xffff; /* lowest page answered NOTREADY */
static uip_ipaddr_t cur_src;
static uint16_t have_tx, have_rx_used;
static uint8_t have_burst; /* HAVEs sent since the last new page */
#endif

/* Page CRCs of verified pages (sent along with each chunk). */
static uint16_t page_crcs[OTA_NUM_PAGES];

static struct ctimer status_timer;
static int mac_backlog(const uip_ipaddr_t *addr);
static uint8_t src_alt;

/* DONE reporting */
static struct ctimer done_timer;
static uint8_t done_acked;

/* Sender state: one job per (child, page) request. */
struct ota_job {
  uip_ipaddr_t addr;
  uint16_t page;
  uint32_t mask;
  uint8_t used;
};
static struct ota_job jobs[OTA_MAX_JOBS];
static uint8_t job_rr;

/* Root state */
static uint8_t done_bitmap[(OTA_MAX_NODE_ID + 8) / 8];
static uint16_t done_count;

/* Energest snapshot at ANNOUNCE(UPDATE) */
static uint64_t e_cpu, e_lpm, e_dlpm, e_tx, e_rx, e_total;

/*---------------------------------------------------------------------------*/
static void
energest_mark(void)
{
  energest_flush();
  e_cpu = energest_type_time(ENERGEST_TYPE_CPU);
  e_lpm = energest_type_time(ENERGEST_TYPE_LPM);
  e_dlpm = energest_type_time(ENERGEST_TYPE_DEEP_LPM);
  e_tx = energest_type_time(ENERGEST_TYPE_TRANSMIT);
  e_rx = energest_type_time(ENERGEST_TYPE_LISTEN);
  e_total = ENERGEST_GET_TOTAL_TIME();
}
/*---------------------------------------------------------------------------*/
static unsigned long
to_ms(uint64_t t)
{
  return (unsigned long)(t * 1000 / ENERGEST_SECOND);
}
/*---------------------------------------------------------------------------*/
static void
energest_report(const char *tag)
{
  energest_flush();
  /* Parsed by the Cooja script / analysis tools: keep the format stable. */
  LOG_INFO("ENERGY %s v=%u total_ms=%lu cpu_ms=%lu lpm_ms=%lu dlpm_ms=%lu tx_ms=%lu rx_ms=%lu\n",
           tag, info.version,
           to_ms(ENERGEST_GET_TOTAL_TIME() - e_total),
           to_ms(energest_type_time(ENERGEST_TYPE_CPU) - e_cpu),
           to_ms(energest_type_time(ENERGEST_TYPE_LPM) - e_lpm),
           to_ms(energest_type_time(ENERGEST_TYPE_DEEP_LPM) - e_dlpm),
           to_ms(energest_type_time(ENERGEST_TYPE_TRANSMIT) - e_tx),
           to_ms(energest_type_time(ENERGEST_TYPE_LISTEN) - e_rx));
}
/*---------------------------------------------------------------------------*/
static void
stats_report(void)
{
  LOG_INFO("STATS v=%u pages=%u/%u rx=%lu dup=%lu stale=%lu crc_err=%lu parity_fix=%u "
           "page_err=%u img_err=%u req_tx=%lu req_rx=%lu timeouts=%u notready=%u "
           "src_switch=%u tx=%lu tx_backoff=%lu jobs_drop=%u\n",
           info.version, pages_done, info.num_pages,
           (unsigned long)stats.chunks_rx, (unsigned long)stats.chunks_dup,
           (unsigned long)stats.chunks_stale, (unsigned long)stats.chunk_crc_err,
           stats.parity_recovered, stats.page_crc_err, stats.image_crc_err,
           (unsigned long)stats.reqs_tx, (unsigned long)stats.reqs_rx,
           stats.timeouts, stats.notready_rx, stats.src_switches,
           (unsigned long)stats.chunks_tx, (unsigned long)stats.tx_backoffs,
           stats.jobs_dropped);
}
/*---------------------------------------------------------------------------*/
static void
status_report(void *ptr)
{
  LOG_INFO("STATUS v=%u pages=%u/%u parent=", info.version, pages_done, info.num_pages);
  LOG_INFO_6ADDR(uip_ds6_defrt_choose());
  LOG_INFO_(" alt=%u src_switch=%u", src_alt, stats.src_switches);
#if ROUTING_CONF_RPL_CLASSIC
  {
    rpl_dag_t *dag = rpl_get_any_dag();
    if(dag != NULL) {
      LOG_INFO_(" rank=%u rplpar=", dag->rank);
      LOG_INFO_6ADDR(dag->preferred_parent ? rpl_parent_get_ipaddr(dag->preferred_parent) : NULL);
    }
  }
#elif ROUTING_CONF_RPL_LITE
  if(curr_instance.used) {
    LOG_INFO_(" rank=%u rplpar=", curr_instance.dag.rank);
    LOG_INFO_6ADDR(curr_instance.dag.preferred_parent
                   ? rpl_neighbor_get_ipaddr(curr_instance.dag.preferred_parent) : NULL);
  }
#endif
  LOG_INFO_(" rx=%lu timeouts=%u notready=%u req_rx=%lu tx=%lu backoff=%lu qfree=%u\n",
            (unsigned long)stats.chunks_rx, stats.timeouts, stats.notready_rx,
            (unsigned long)stats.reqs_rx, (unsigned long)stats.chunks_tx,
            (unsigned long)stats.tx_backoffs, (unsigned)queuebuf_numfree());
#if MAC_CONF_WITH_TSCH && OTA_DEBUG_JOBS
  {
    uint8_t i;
    LOG_INFO("JOBS tsch_q=%d", tsch_queue_global_packet_count());
    for(i = 0; i < OTA_MAX_JOBS; i++) {
      if(jobs[i].used) {
        LOG_INFO_(" [%02x p%u m%lx b%d]", jobs[i].addr.u8[15], jobs[i].page,
                  (unsigned long)jobs[i].mask, mac_backlog(&jobs[i].addr));
      }
    }
    LOG_INFO_("\n");
  }
#endif
  ctimer_set(&status_timer, OTA_STATUS_PERIOD, status_report, NULL);
}
/*---------------------------------------------------------------------------*/
/* Periodic network snapshot from boot (all phases), for ota-viz/analysis:
 * RPL rank and preferred parent, TSCH time source, neighbour/route counts. */
static struct ctimer net_timer;

static void
net_report(void *ptr)
{
  LOG_INFO("NET assoc=%u nbrs=%u routes=%u", MAC_CONF_WITH_TSCH ? tsch_is_associated : 1,
           uip_ds6_nbr_num(), uip_ds6_route_num_routes());
#if ROUTING_CONF_RPL_CLASSIC
  {
    rpl_dag_t *dag = rpl_get_any_dag();
    LOG_INFO_(" rank=%u parent=", dag != NULL ? dag->rank : 0xffff);
    LOG_INFO_6ADDR(dag != NULL && dag->preferred_parent
                   ? rpl_parent_get_ipaddr(dag->preferred_parent) : NULL);
  }
#elif ROUTING_CONF_RPL_LITE
  LOG_INFO_(" rank=%u parent=", curr_instance.used ? curr_instance.dag.rank : 0xffff);
  LOG_INFO_6ADDR(curr_instance.used && curr_instance.dag.preferred_parent
                 ? rpl_neighbor_get_ipaddr(curr_instance.dag.preferred_parent) : NULL);
#endif
  LOG_INFO_("\n");
  ctimer_set(&net_timer, OTA_NET_STATUS_PERIOD, net_report, NULL);
}
/*---------------------------------------------------------------------------*/
/* Message helpers                                                           */
/*---------------------------------------------------------------------------*/
static void
send_msg(void *msg, uint16_t len, uint16_t crc_off, const uip_ipaddr_t *to)
{
  uint16_t crc = ota_msg_crc(msg, len, crc_off);
  memcpy((uint8_t *)msg + crc_off, &crc, sizeof(crc));
  simple_udp_sendto(&udp_conn, msg, len, to);
}
/*---------------------------------------------------------------------------*/
static uint8_t
msg_crc_ok(const uint8_t *buf, uint16_t len, uint16_t crc_off)
{
  uint16_t crc;

  if(len < crc_off + 2) {
    return 0;
  }
  memcpy(&crc, buf + crc_off, sizeof(crc));
  return crc == ota_msg_crc(buf, len, crc_off);
}
/*---------------------------------------------------------------------------*/
/* ANNOUNCE (Trickle)                                                        */
/*---------------------------------------------------------------------------*/
static void
announce_send_to(const uip_ipaddr_t *to)
{
  ota_msg_announce_t m;

  m.type = OTA_MSG_ANNOUNCE;
  m.phase = (info.phase & OTA_ANN_PHASE_MASK) | (uint8_t)(info.mode << OTA_ANN_MODE_SHIFT);
  m.version = info.version;
  m.image_size = info.image_size;
  m.image_crc32 = info.image_crc32;
  m.num_pages = info.num_pages;
  m.chunk_size = info.chunk_size;
  m.chunks_per_page = info.chunks_per_page;
  send_msg(&m, sizeof(m), offsetof(ota_msg_announce_t, crc), to);
}
/*---------------------------------------------------------------------------*/
static void
announce_send(void *ptr, uint8_t suppress)
{
  uip_ipaddr_t mcast;

  if(suppress == TRICKLE_TIMER_TX_SUPPRESS || info.phase == OTA_PHASE_NONE) {
    return;
  }
  uip_create_linklocal_allnodes_mcast(&mcast);
  announce_send_to(&mcast);
}
/*---------------------------------------------------------------------------*/
/* Broadcast fallback: we got a REQ for a version we never heard announced
 * (all Trickle broadcasts missed) -> ask the requester for a unicast copy. */
static void
ann_req_send(const uip_ipaddr_t *to, uint16_t version)
{
  static struct timer limit;
  ota_msg_ann_req_t m;

  if(timer_expired(&limit) || limit.interval == 0) {
    timer_set(&limit, CLOCK_SECOND * 2);
    m.type = OTA_MSG_ANN_REQ;
    m.version = version;
    send_msg(&m, sizeof(m), offsetof(ota_msg_ann_req_t, crc), to);
    LOG_INFO("missed announcement of v%u, asking neighbour\n", version);
  }
}
/*---------------------------------------------------------------------------*/
static void
handle_ann_req(const uip_ipaddr_t *from, const uint8_t *buf, uint16_t len)
{
  ota_msg_ann_req_t m;

  if(len != sizeof(m) || !msg_crc_ok(buf, len, offsetof(ota_msg_ann_req_t, crc))) {
    return;
  }
  memcpy(&m, buf, sizeof(m));
  if(info.phase != OTA_PHASE_NONE && info.version >= m.version) {
    announce_send_to(from);
  }
}
/*---------------------------------------------------------------------------*/
static void
announce_kick(void)
{
  if(tt.i_cur == TRICKLE_TIMER_IS_STOPPED) {
    /* trickle_timer_set() starts with a random I in [Imin, Imax] (RFC 6206);
     * new information must go out fast, so drop straight to Imin. */
    trickle_timer_set(&tt, announce_send, NULL);
  }
  trickle_timer_inconsistency(&tt);
}
/*---------------------------------------------------------------------------*/
static void
clear_jobs(void)
{
  memset(jobs, 0, sizeof(jobs));
}
/*---------------------------------------------------------------------------*/
static void
enter_update(void)
{
  memset(&stats, 0, sizeof(stats));
#if OTA_TRICKLE_HAVE
  have_wait_page = 0xffff;
  have_tx = have_rx_used = 0;
#endif
  clear_jobs();
  done_acked = 0;
  image_ok = is_root;
  pages_done = is_root ? info.num_pages : 0;
  rx_page = 0;
  rx_mask = 0;
  t_begin = clock_time();
  update_active = 1;
  energest_mark();
  ctimer_set(&status_timer, OTA_STATUS_PERIOD, status_report, NULL);
  LOG_INFO("UPDATE v=%u size=%lu pages=%u crc32=%08lx\n", info.version,
           (unsigned long)info.image_size, info.num_pages,
           (unsigned long)info.image_crc32);
  ota_sched_update_begin(&info);
  if(!is_root) {
    ota_image_prepare(info.image_size);
    process_post(&ota_client_process, ev_start, NULL);
  }
}
/*---------------------------------------------------------------------------*/
static void
leave_update(void)
{
  uint8_t was_active = update_active;

  update_active = 0;
  clear_jobs();
  ctimer_stop(&done_timer);
  ctimer_stop(&status_timer);
  process_post(&ota_client_process, ev_stop, NULL);
#if OTA_TRICKLE_HAVE
  if(tt_have.i_cur != TRICKLE_TIMER_IS_STOPPED) {
    trickle_timer_stop(&tt_have);
  }
  have_wait_page = 0xffff;
#endif
  if(was_active) {
    LOG_INFO("END v=%u image=%s\n", info.version, image_ok ? "OK" : "INCOMPLETE");
    stats_report();
#if OTA_TRICKLE_HAVE
    LOG_INFO("HAVE v=%u sent=%u used=%u\n", info.version, have_tx, have_rx_used);
#endif
    energest_report("update-total");
    ota_sched_update_end(&info, image_ok);
  }
}
/*---------------------------------------------------------------------------*/
static void
handle_announce(const uint8_t *buf, uint16_t len)
{
  ota_msg_announce_t m;
  uint8_t mode;

  if(len != sizeof(m) || !msg_crc_ok(buf, len, offsetof(ota_msg_announce_t, crc))) {
    return;
  }
  memcpy(&m, buf, sizeof(m));
  mode = m.phase >> OTA_ANN_MODE_SHIFT;
  m.phase &= OTA_ANN_PHASE_MASK;

  if(m.version == info.version && m.phase == info.phase) {
    trickle_timer_consistency(&tt);
    return;
  }
  if(m.version < info.version || (m.version == info.version && m.phase < info.phase)) {
    /* Neighbour is behind: speed up our announcements. */
    trickle_timer_inconsistency(&tt);
    return;
  }
  if(is_root) {
    return; /* the BR is the only source of announcements */
  }
  if(m.image_size > sizeof(page_crcs) / sizeof(page_crcs[0]) * OTA_PAGE_SIZE
     || m.chunk_size != OTA_CHUNK_SIZE || m.chunks_per_page != OTA_CHUNKS_PER_PAGE) {
    LOG_WARN("unsupported image geometry, ignoring v=%u\n", m.version);
    return;
  }

  /* Newer information: adopt it. */
  if(m.version != info.version && update_active) {
    leave_update();
  }
  info.phase = m.phase;
  info.version = m.version;
  info.image_size = m.image_size;
  info.image_crc32 = m.image_crc32;
  info.num_pages = m.num_pages;
  info.chunk_size = m.chunk_size;
  info.chunks_per_page = m.chunks_per_page;
  info.mode = mode;
  announce_kick();

  if(info.phase == OTA_PHASE_UPDATE) {
    enter_update();
  } else if(info.phase == OTA_PHASE_END) {
    leave_update();
  }
}
/*---------------------------------------------------------------------------*/
/* Sender side (every node serves the pages it has verified)                 */
/*---------------------------------------------------------------------------*/
static void
send_notready(const uip_ipaddr_t *to)
{
  ota_msg_notready_t m;

  m.type = OTA_MSG_NOTREADY;
  m.version = info.version;
  m.pages_have = pages_done;
  send_msg(&m, sizeof(m), offsetof(ota_msg_notready_t, crc), to);
}
#if OTA_TRICKLE_HAVE
/*---------------------------------------------------------------------------*/
/* v10 Trickle page announcement                                             */
/*---------------------------------------------------------------------------*/
static void
have_send(void *ptr, uint8_t suppress)
{
  uip_ipaddr_t mcast;
  ota_msg_have_t m;

  if(suppress == TRICKLE_TIMER_TX_SUPPRESS || !update_active ||
     have_burst >= OTA_HAVE_MAX_TX) {
    return;
  }
  have_burst++;
  m.type = OTA_MSG_HAVE;
  m.version = info.version;
  m.pages_have = pages_done;
  uip_create_linklocal_allnodes_mcast(&mcast);
  send_msg(&m, sizeof(m), offsetof(ota_msg_have_t, crc), &mcast);
  have_tx++;
}
/*---------------------------------------------------------------------------*/
/* A page some neighbour was told NOTREADY for is now complete. */
static void
have_page_done(void)
{
  if(have_wait_page == 0xffff || pages_done <= have_wait_page) {
    return;
  }
  have_wait_page = 0xffff;
  have_burst = 0;
  if(tt_have.i_cur == TRICKLE_TIMER_IS_STOPPED) {
    trickle_timer_set(&tt_have, have_send, NULL);
  }
  trickle_timer_inconsistency(&tt_have);
}
/*---------------------------------------------------------------------------*/
static void
handle_have(const uip_ipaddr_t *from, const uint8_t *buf, uint16_t len)
{
  ota_msg_have_t m;

  if(len != sizeof(m) || !msg_crc_ok(buf, len, offsetof(ota_msg_have_t, crc))) {
    return;
  }
  memcpy(&m, buf, sizeof(m));
  if(!update_active || m.version != info.version) {
    return;
  }
  if(m.pages_have == pages_done && tt_have.i_cur != TRICKLE_TIMER_IS_STOPPED) {
    trickle_timer_consistency(&tt_have);
  }
  if(!image_ok && m.pages_have > rx_page && uip_ipaddr_cmp(from, &cur_src)) {
    process_post(&ota_client_process, ev_have, NULL);
  }
}
#endif /* OTA_TRICKLE_HAVE */
/*---------------------------------------------------------------------------*/
static void
handle_req(const uip_ipaddr_t *from, const uint8_t *buf, uint16_t len)
{
  ota_msg_req_t m;
  struct ota_job *free_job = NULL;
  uint8_t i;

  if(len != sizeof(m) || !msg_crc_ok(buf, len, offsetof(ota_msg_req_t, crc))) {
    return;
  }
  memcpy(&m, buf, sizeof(m));
  if(m.version > info.version) {
    ann_req_send(from, m.version);
    return;
  }
  if(!update_active && m.version == info.version && info.phase == OTA_PHASE_END) {
    announce_send_to(from); /* requester missed the END broadcast */
    return;
  }
  if(!update_active || m.version != info.version) {
    return;
  }
  stats.reqs_rx++;
  if(m.page >= info.num_pages) {
    return;
  }
  if(m.page >= pages_done) {
    send_notready(from);
#if OTA_TRICKLE_HAVE
    if(m.page < have_wait_page) {
      have_wait_page = m.page;
    }
#endif
    return;
  }
  m.mask &= DATA_MASK(ota_page_chunks(m.page)) | PARITY_BIT;

  for(i = 0; i < OTA_MAX_JOBS; i++) {
    if(jobs[i].used && uip_ipaddr_cmp(&jobs[i].addr, from)) {
      /* A child asks for one page at a time: a new request replaces the
       * old one (which was either finished or timed out at the child). */
      jobs[i].page = m.page;
      jobs[i].mask = m.mask;
      process_poll(&ota_server_process);
      return;
    }
    if(!jobs[i].used && free_job == NULL) {
      free_job = &jobs[i];
    }
  }
  if(free_job == NULL) {
    stats.jobs_dropped++; /* child will time out and retry */
    return;
  }
  uip_ipaddr_copy(&free_job->addr, from);
  free_job->page = m.page;
  free_job->mask = m.mask;
  free_job->used = 1;
  process_poll(&ota_server_process);
}
/*---------------------------------------------------------------------------*/
static void
send_chunk(struct ota_job *j, uint8_t idx)
{
  static uint8_t buf[sizeof(ota_msg_data_t) + OTA_CHUNK_SIZE];
  ota_msg_data_t h;
  uint8_t clen = ota_chunk_len(j->page, idx);

  h.type = OTA_MSG_DATA;
  h.version = info.version;
  h.page = j->page;
  h.chunk = idx;
  h.len = clen;
  h.page_crc = page_crcs[j->page];
  h.crc = 0;
  memcpy(buf, &h, sizeof(h));
  if(idx == PARITY_IDX) {
    ota_page_parity(j->page, buf + sizeof(h));
  } else {
    ota_image_read((uint32_t)j->page * OTA_PAGE_SIZE + (uint32_t)idx * OTA_CHUNK_SIZE,
                   buf + sizeof(h), clen);
  }
  send_msg(buf, sizeof(h) + clen, offsetof(ota_msg_data_t, crc), &j->addr);
  stats.chunks_tx++;
}
/*---------------------------------------------------------------------------*/
/* Frames already waiting in the MAC queue for this neighbour. */
static int
mac_backlog(const uip_ipaddr_t *addr)
{
#if MAC_CONF_WITH_TSCH
  const uip_lladdr_t *ll = uip_ds6_nbr_lladdr_from_ipaddr(addr);
  int n;

  if(ll != NULL) {
    /* -1: no TSCH queue for this neighbour yet */
    n = tsch_queue_nbr_packet_count(tsch_queue_get_nbr((const linkaddr_t *)ll));
    return n < 0 ? 0 : n;
  }
#endif
  return 0;
}
/*---------------------------------------------------------------------------*/
/* OTA data must not starve other traffic. In a shared Tx cell
 * (Orchestra sender-based) TSCH serves the *first* neighbour in its table
 * that has a packet, so a continuously refilled OTA queue towards a child
 * starves keep-alives/DAOs/REQs towards the parent -> desync, RPL breaks.
 * Hence: no new OTA frame while something waits for the parent (time
 * source); give up waiting after OTA_MAC_IDLE_MAX_WAIT so a stuck packet
 * cannot stop dissemination for good. */
static uint8_t
mac_busy(void)
{
#if MAC_CONF_WITH_TSCH && OTA_MAC_IDLE_ONLY
  static clock_time_t busy_since;
  static uint8_t was_busy;
  const uip_ipaddr_t *parent = uip_ds6_defrt_choose();
  uint8_t busy;
  uint8_t i;

  /* At most one OTA frame in the MAC at a time (over all children):
   * otherwise TSCH, which serves the first neighbour in its table, would
   * favour one child and our round-robin would be meaningless. */
  for(i = 0; i < OTA_MAX_JOBS; i++) {
    if(jobs[i].used && mac_backlog(&jobs[i].addr) > 0) {
      return 1;
    }
  }
  busy = tsch_queue_nbr_packet_count(tsch_queue_get_time_source()) > 0
    || (parent != NULL && mac_backlog(parent) > 0);
  if(!busy) {
    was_busy = 0;
    return 0;
  }
  if(!was_busy) {
    was_busy = 1;
    busy_since = clock_time();
  }
  return clock_time() - busy_since < OTA_MAC_IDLE_MAX_WAIT;
#else
  return 0;
#endif
}
/*---------------------------------------------------------------------------*/
/* Round-robin over pending jobs, skipping children whose MAC queue already
 * holds OTA_NBR_WINDOW frames: a slow/broken link must not hog the shared
 * queuebuf pool and starve the other children. */
static struct ota_job *
next_job(uint8_t *any)
{
  uint8_t i, k;

  *any = 0;
  for(i = 0; i < OTA_MAX_JOBS; i++) {
    k = (job_rr + i) % OTA_MAX_JOBS;
    if(jobs[k].used) {
      *any = 1;
      if(mac_backlog(&jobs[k].addr) < OTA_NBR_WINDOW) {
        job_rr = (k + 1) % OTA_MAX_JOBS;
        return &jobs[k];
      }
    }
  }
  return NULL;
}
/*---------------------------------------------------------------------------*/
PROCESS_THREAD(ota_server_process, ev, data)
{
  static struct etimer et;
  struct ota_job *j;
  uint8_t idx, any;

  PROCESS_BEGIN();

  while(1) {
    j = next_job(&any);
    if(!any) {
      PROCESS_WAIT_EVENT_UNTIL(ev == PROCESS_EVENT_POLL);
      continue;
    }
    if(j == NULL || mac_busy() || queuebuf_numfree() <= OTA_QUEUEBUF_RESERVE) {
      /* MAC queues are full: back-pressure instead of dropping. */
      stats.tx_backoffs++;
      etimer_set(&et, OTA_TX_INTERVAL);
      PROCESS_WAIT_EVENT_UNTIL(etimer_expired(&et));
      continue;
    }
    for(idx = 0; idx <= PARITY_IDX; idx++) {
      if(j->mask & ((uint32_t)1 << idx)) {
        break;
      }
    }
    if(idx <= PARITY_IDX) {
      j->mask &= ~((uint32_t)1 << idx);
      send_chunk(j, idx);
    }
    if(j->mask == 0) {
      j->used = 0;
    }
    etimer_set(&et, OTA_TX_INTERVAL);
    PROCESS_WAIT_EVENT_UNTIL(etimer_expired(&et));
  }

  PROCESS_END();
}
/*---------------------------------------------------------------------------*/
/* Receiver side                                                             */
/*---------------------------------------------------------------------------*/
static uint32_t
rx_missing(void)
{
  return DATA_MASK(ota_page_chunks(rx_page)) & ~rx_mask;
}
/*---------------------------------------------------------------------------*/
static void
page_check(void)
{
  uint32_t missing = rx_missing();
  uint8_t buf[OTA_CHUNK_SIZE];
  uint8_t idx, c, i, len;
  uint32_t base = (uint32_t)rx_page * OTA_PAGE_SIZE;

  if(missing != 0) {
    /* Exactly one data chunk missing + parity present -> rebuild it. */
    if((rx_mask & PARITY_BIT) == 0 || (missing & (missing - 1)) != 0) {
      return;
    }
    for(idx = 0; !(missing & ((uint32_t)1 << idx)); idx++);
    memcpy(buf, rx_parity, OTA_CHUNK_SIZE);
    for(c = 0; c < ota_page_chunks(rx_page); c++) {
      uint8_t tmp[OTA_CHUNK_SIZE];
      if(c == idx) {
        continue;
      }
      len = ota_chunk_len(rx_page, c);
      ota_image_read(base + (uint32_t)c * OTA_CHUNK_SIZE, tmp, len);
      for(i = 0; i < len; i++) {
        buf[i] ^= tmp[i];
      }
    }
    ota_image_write(base + (uint32_t)idx * OTA_CHUNK_SIZE, buf, ota_chunk_len(rx_page, idx));
    rx_mask |= (uint32_t)1 << idx;
    stats.parity_recovered++;
  }

  if(ota_page_crc(rx_page) != rx_page_crc) {
    LOG_WARN("page %u CRC mismatch, re-fetching\n", rx_page);
    stats.page_crc_err++;
    rx_mask = 0;
  } else {
    page_crcs[rx_page] = rx_page_crc;
    pages_done = ++rx_page;
#if OTA_TRICKLE_HAVE
    have_page_done();
#endif
    rx_mask = 0;
    if(pages_done % 20 == 0 || pages_done == info.num_pages) {
      LOG_INFO("progress %u/%u pages\n", pages_done, info.num_pages);
    }
  }
  process_post(&ota_client_process, ev_progress, NULL);
}
/*---------------------------------------------------------------------------*/
static void
handle_data(uint8_t *buf, uint16_t len)
{
  ota_msg_data_t h;
  uint8_t clen;

  if(len < sizeof(h)) {
    return;
  }
#if OTA_BITERR_PER_10K
  if((random_rand() % 10000) < OTA_BITERR_PER_10K) {
    uint16_t bit = random_rand() % (len * 8);
    buf[bit / 8] ^= 1 << (bit % 8);
  }
#endif
  if(!msg_crc_ok(buf, len, offsetof(ota_msg_data_t, crc))) {
    stats.chunk_crc_err++;
    return;
  }
  memcpy(&h, buf, sizeof(h));
  if(!update_active || is_root || image_ok
     || h.version != info.version || h.page != rx_page) {
    stats.chunks_stale++;
    return;
  }
  if(h.chunk > PARITY_IDX || len != sizeof(h) + h.len
     || h.len != ota_chunk_len(h.page, h.chunk) || h.len == 0) {
    stats.chunk_crc_err++;
    return;
  }
  last_rx = clock_time();
  if(rx_mask & ((uint32_t)1 << h.chunk)) {
    stats.chunks_dup++;
    return;
  }
  stats.chunks_rx++;
  if(rx_mask == 0) {
    rx_page_crc = h.page_crc;
  } else if(rx_page_crc != h.page_crc) {
    /* Chunks from different senders disagree: start the page over. */
    rx_mask = 0;
    rx_page_crc = h.page_crc;
  }
  clen = h.len;
  if(h.chunk == PARITY_IDX) {
    memcpy(rx_parity, buf + sizeof(h), clen);
  } else {
    ota_image_write((uint32_t)h.page * OTA_PAGE_SIZE + (uint32_t)h.chunk * OTA_CHUNK_SIZE,
                    buf + sizeof(h), clen);
  }
  rx_mask |= (uint32_t)1 << h.chunk;
  page_check();
}
/*---------------------------------------------------------------------------*/
static void
handle_notready(const uint8_t *buf, uint16_t len)
{
  ota_msg_notready_t m;

  if(len != sizeof(m) || !msg_crc_ok(buf, len, offsetof(ota_msg_notready_t, crc))) {
    return;
  }
  memcpy(&m, buf, sizeof(m));
  if(update_active && m.version == info.version && m.pages_have <= rx_page) {
    stats.notready_rx++;
    process_post(&ota_client_process, ev_notready, NULL);
  }
}
/*---------------------------------------------------------------------------*/
static void
send_req(const uip_ipaddr_t *parent)
{
  ota_msg_req_t m;

  m.type = OTA_MSG_REQ;
  m.version = info.version;
  m.page = rx_page;
  /* Fresh page: ask for everything incl. parity. Retry: only what's missing
   * (parity is useless once the page has been partly re-requested). */
  m.mask = (rx_mask == 0 && OTA_USE_PARITY) ? (rx_missing() | PARITY_BIT) : rx_missing();
  send_msg(&m, sizeof(m), offsetof(ota_msg_req_t, crc), parent);
  stats.reqs_tx++;
}
/*---------------------------------------------------------------------------*/
static void
done_send(void *ptr)
{
  ota_msg_done_t m;
  uip_ipaddr_t root;

  if(!update_active || done_acked) {
    return;
  }
  if(NETSTACK_ROUTING.get_root_ipaddr(&root)) {
    m.type = OTA_MSG_DONE;
    m.version = info.version;
    m.node_id = node_id;
    m.image_crc32 = info.image_crc32;
    m.elapsed_ms = elapsed_ms;
    send_msg(&m, sizeof(m), offsetof(ota_msg_done_t, crc), &root);
  }
  ctimer_set(&done_timer, OTA_DONE_RETRY / 2 + random_rand() % (OTA_DONE_RETRY / 2),
             done_send, NULL);
}
/*---------------------------------------------------------------------------*/
static void
handle_done_ack(const uint8_t *buf, uint16_t len)
{
  ota_msg_done_ack_t m;

  if(len != sizeof(m) || !msg_crc_ok(buf, len, offsetof(ota_msg_done_ack_t, crc))) {
    return;
  }
  memcpy(&m, buf, sizeof(m));
  if(m.version == info.version && m.node_id == node_id) {
    done_acked = 1;
    ctimer_stop(&done_timer);
  }
}
/*---------------------------------------------------------------------------*/
/* Source selection. Normally the RPL preferred parent (default route). If it
 * makes no progress for OTA_STALL_LIMIT rounds (NOTREADY / timeouts), e.g.
 * during a transient RPL loop or after losing the parent, try the other
 * IPv6 neighbours round-robin (Deluge-like fallback). After OTA_ALT_PAGES
 * pages from an alternative source, go back to the tree path.            */
static uip_ipaddr_t src_addr;
static uint8_t src_stall, alt_idx;
static uint16_t alt_pages;

static const uip_ipaddr_t *
pick_source(void)
{
  const uip_ipaddr_t *parent = uip_ds6_defrt_choose();
  uip_ds6_nbr_t *nbr;
  uint8_t i;

  /* The scheduler may confine OTA traffic to tree edges (ota-sched.h). */
  if(!ota_sched_alt_source_allowed()) {
    src_alt = 0;
    alt_idx = 0;
    src_stall = 0;
    return parent;
  }
  if(src_alt && alt_pages >= OTA_ALT_PAGES) {
    src_alt = 0;
    alt_idx = 0;
  }
  if(src_stall >= OTA_STALL_LIMIT || (parent == NULL && !src_alt)) {
    src_stall = 0;
    for(i = 0, nbr = uip_ds6_nbr_head(); nbr != NULL && i < alt_idx;
        nbr = uip_ds6_nbr_next(nbr), i++);
    if(parent != NULL && nbr != NULL && uip_ipaddr_cmp(&nbr->ipaddr, parent)) {
      nbr = uip_ds6_nbr_next(nbr);
      alt_idx++;
    }
    if(nbr != NULL) {
      alt_idx++;
      src_alt = 1;
      alt_pages = 0;
      uip_ipaddr_copy(&src_addr, &nbr->ipaddr);
      stats.src_switches++;
      LOG_INFO("source stalled, trying neighbour ");
      LOG_INFO_6ADDR(&src_addr);
      LOG_INFO_("\n");
    } else {
      /* Tried every neighbour: back to the preferred parent. */
      src_alt = 0;
      alt_idx = 0;
    }
  }
  return src_alt ? &src_addr : parent;
}
/*---------------------------------------------------------------------------*/
PROCESS_THREAD(ota_client_process, ev, data)
{
  static struct etimer et;
  static uint8_t stop;
  static uint16_t req_page;
  const uip_ipaddr_t *src;
  uint32_t crc;

  PROCESS_BEGIN();

  while(1) {
    PROCESS_WAIT_EVENT_UNTIL(ev == ev_start);
    stop = 0;
    src_alt = src_stall = alt_idx = 0;

    while(!stop && !image_ok) {
      /* Fetch pages one by one from the selected source. */
      while(!stop && rx_page < info.num_pages) {
        ota_sched_rx_window(0); /* v9a: closed between requests (re-opened just before the next one) */
        src = pick_source();
        if(src == NULL) {
          etimer_set(&et, CLOCK_SECOND);
          PROCESS_WAIT_EVENT_UNTIL(etimer_expired(&et) || ev == ev_stop);
          stop = (ev == ev_stop);
          continue;
        }
        req_page = rx_page;
#if OTA_TRICKLE_HAVE
        uip_ipaddr_copy(&cur_src, src);
#endif
        ota_sched_rx_window(1); /* v9a: listen in OTA RX cells only while a request is outstanding */
        send_req(src);
        last_rx = clock_time();
        etimer_set(&et, OTA_REQ_TIMEOUT);
        while(1) {
          PROCESS_WAIT_EVENT();
          if(ev == ev_stop) {
            stop = 1;
            break;
          }
          if(ev == ev_progress) {
            /* page done (or page CRC failure): request again */
            if(rx_page != req_page) {
              src_stall = 0;
              alt_pages += src_alt;
            }
            break;
          }
          if(ev == ev_notready) {
            src_stall++;
            ota_sched_rx_window(0); /* v9a: no data expected during the back-off */
#if OTA_TRICKLE_HAVE
            /* wait for the source's HAVE (Trickle), or fall back to polling */
            etimer_set(&et, OTA_HAVE_FALLBACK / 2
                       + random_rand() % (OTA_HAVE_FALLBACK / 2 + 1));
            PROCESS_WAIT_EVENT_UNTIL(etimer_expired(&et) || ev == ev_stop || ev == ev_have);
            if(ev == ev_have) {
              have_rx_used++;
              src_stall = 0;
            }
#else
            etimer_set(&et, OTA_NOTREADY_BACKOFF / 2
                       + random_rand() % (OTA_NOTREADY_BACKOFF / 2 + 1));
            PROCESS_WAIT_EVENT_UNTIL(etimer_expired(&et) || ev == ev_stop);
#endif
            stop = (ev == ev_stop);
            break;
          }
          if(ev == PROCESS_EVENT_TIMER && etimer_expired(&et)) {
            if(clock_time() - last_rx < OTA_REQ_TIMEOUT) {
              /* Still receiving; wait for the rest of the burst. */
              etimer_set(&et, OTA_REQ_TIMEOUT - (clock_time() - last_rx));
              continue;
            }
            stats.timeouts++;
            src_stall++;
            break;
          }
        }
      }
      if(stop) {
        break;
      }

      /* All pages verified individually: end-to-end check. */
      crc = ota_image_crc32(info.image_size);
      if(crc == info.image_crc32) {
        image_ok = 1;
        elapsed_ms = (uint32_t)((clock_time() - t_begin) * 1000 / CLOCK_SECOND);
        LOG_INFO("IMAGE OK v=%u crc32=%08lx time_ms=%lu\n", info.version,
                 (unsigned long)crc, (unsigned long)elapsed_ms);
        stats_report();
        energest_report("until-image-ok");
        done_send(NULL);
      } else {
        LOG_ERR("IMAGE CRC32 mismatch (%08lx != %08lx), restarting\n",
                (unsigned long)crc, (unsigned long)info.image_crc32);
        stats.image_crc_err++;
        ota_image_prepare(info.image_size);
        pages_done = rx_page = 0;
        rx_mask = 0;
      }
    }
  }

  PROCESS_END();
}
/*---------------------------------------------------------------------------*/
/* Border router                                                             */
/*---------------------------------------------------------------------------*/
static void
handle_done(const uip_ipaddr_t *from, const uint8_t *buf, uint16_t len)
{
  ota_msg_done_t m;
  ota_msg_done_ack_t a;

  if(len != sizeof(m) || !msg_crc_ok(buf, len, offsetof(ota_msg_done_t, crc))) {
    return;
  }
  memcpy(&m, buf, sizeof(m));
  if(m.version != info.version || m.image_crc32 != info.image_crc32
     || m.node_id > OTA_MAX_NODE_ID) {
    return;
  }
  if(!(done_bitmap[m.node_id / 8] & (1 << (m.node_id % 8)))) {
    done_bitmap[m.node_id / 8] |= 1 << (m.node_id % 8);
    done_count++;
    LOG_INFO("DONE node=%u time_ms=%lu (%u/%u)\n", m.node_id,
             (unsigned long)m.elapsed_ms, done_count, OTA_EXPECTED_NODES);
    if(done_count >= OTA_EXPECTED_NODES) {
      process_poll(&ota_root_process);
    }
  }
  if(info.phase == OTA_PHASE_END) {
    announce_send_to(from); /* reporter missed the END broadcast */
  }
  a.type = OTA_MSG_DONE_ACK;
  a.version = info.version;
  a.node_id = m.node_id;
  send_msg(&a, sizeof(a), offsetof(ota_msg_done_ack_t, crc), from);
}
/*---------------------------------------------------------------------------*/
int
ota_root_start_update(void)
{
  if(!is_root || update_active) {
    return 0;
  }
  info.phase = OTA_PHASE_UPDATE;
  info.version++;
  info.image_size = OTA_IMAGE_SIZE;
  info.num_pages = OTA_NUM_PAGES;
  info.chunk_size = OTA_CHUNK_SIZE;
  info.chunks_per_page = OTA_CHUNKS_PER_PAGE;
  info.mode = OTA_ROOT_MODE;

  /* "New firmware arrived at the BR". */
  ota_image_generate(info.image_size, info.version);
  info.image_crc32 = ota_image_crc32(info.image_size);
  for(rx_page = 0; rx_page < info.num_pages; rx_page++) {
    page_crcs[rx_page] = ota_page_crc(rx_page);
  }
  memset(done_bitmap, 0, sizeof(done_bitmap));
  done_count = 0;

  enter_update();
  announce_kick();
  process_poll(&ota_root_process);
  return 1;
}
/*---------------------------------------------------------------------------*/
PROCESS_THREAD(ota_root_process, ev, data)
{
  static struct etimer et;
  static clock_time_t t_start;

  PROCESS_BEGIN();

#if OTA_START_DELAY > 0
  etimer_set(&et, OTA_START_DELAY);
#endif

  while(1) {
    PROCESS_WAIT_EVENT();
    if(!update_active) {
      if((ev == PROCESS_EVENT_TIMER && etimer_expired(&et))
         || (ev == serial_line_event_message && data != NULL
             && strcmp((const char *)data, "ota start") == 0)) {
        LOG_INFO("new firmware received at BR, starting dissemination\n");
        if(ota_root_start_update()) {
          t_start = clock_time();
          etimer_set(&et, OTA_GLOBAL_TIMEOUT);
        }
      }
      continue;
    }
    if(done_count >= OTA_EXPECTED_NODES
       || (ev == PROCESS_EVENT_TIMER && etimer_expired(&et))
       || (ev == serial_line_event_message && data != NULL
           && strcmp((const char *)data, "ota end") == 0)) {
      LOG_INFO("ALL DONE %u/%u nodes in %lu ms, sending END\n", done_count,
               OTA_EXPECTED_NODES,
               (unsigned long)((clock_time() - t_start) * 1000 / CLOCK_SECOND));
      etimer_stop(&et);
      info.phase = OTA_PHASE_END;
      announce_kick();
      leave_update();
    }
  }

  PROCESS_END();
}
/*---------------------------------------------------------------------------*/
static void
udp_rx(struct simple_udp_connection *c, const uip_ipaddr_t *sender_addr,
       uint16_t sender_port, const uip_ipaddr_t *receiver_addr,
       uint16_t receiver_port, const uint8_t *data, uint16_t datalen)
{
  static uint8_t buf[sizeof(ota_msg_data_t) + OTA_CHUNK_SIZE];

  if(datalen == 0 || datalen > sizeof(buf)) {
    return;
  }
  memcpy(buf, data, datalen); /* aligned, writable copy */
  switch(buf[0]) {
  case OTA_MSG_ANNOUNCE:
    handle_announce(buf, datalen);
    break;
  case OTA_MSG_REQ:
    handle_req(sender_addr, buf, datalen);
    break;
  case OTA_MSG_DATA:
    handle_data(buf, datalen);
    break;
  case OTA_MSG_NOTREADY:
    handle_notready(buf, datalen);
    break;
  case OTA_MSG_DONE:
    if(is_root) {
      handle_done(sender_addr, buf, datalen);
    }
    break;
  case OTA_MSG_DONE_ACK:
    handle_done_ack(buf, datalen);
    break;
  case OTA_MSG_ANN_REQ:
    handle_ann_req(sender_addr, buf, datalen);
    break;
#if OTA_TRICKLE_HAVE
  case OTA_MSG_HAVE:
    handle_have(sender_addr, buf, datalen);
    break;
#endif
  }
}
/*---------------------------------------------------------------------------*/
void
ota_init(uint8_t root)
{
  is_root = root;
  memset(&info, 0, sizeof(info));
  ev_start = process_alloc_event();
  ev_progress = process_alloc_event();
  ev_notready = process_alloc_event();
  ev_stop = process_alloc_event();
#if OTA_TRICKLE_HAVE
  ev_have = process_alloc_event();
  trickle_timer_config(&tt_have, OTA_HAVE_IMIN, OTA_HAVE_IMAX, OTA_HAVE_K);
#endif
  simple_udp_register(&udp_conn, OTA_UDP_PORT, NULL, OTA_UDP_PORT, udp_rx);
  trickle_timer_config(&tt, OTA_TRICKLE_IMIN, OTA_TRICKLE_IMAX, OTA_TRICKLE_K);
  process_start(&ota_server_process, NULL);
  process_start(&ota_client_process, NULL);
#if OTA_NET_STATUS_PERIOD
  ctimer_set(&net_timer, OTA_NET_STATUS_PERIOD, net_report, NULL);
#endif
  if(is_root) {
    process_start(&ota_root_process, NULL);
  }
}
/*---------------------------------------------------------------------------*/
const ota_info_t *
ota_get_info(void)
{
  return &info;
}
/*---------------------------------------------------------------------------*/
uint8_t
ota_is_update_active(void)
{
  return update_active;
}
/*---------------------------------------------------------------------------*/
uint16_t
ota_pages_complete(void)
{
  return pages_done;
}
/*---------------------------------------------------------------------------*/
const ota_stats_t *
ota_get_stats(void)
{
  return &stats;
}
/*---------------------------------------------------------------------------*/
