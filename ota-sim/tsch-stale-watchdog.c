/*
 * Workaround for head-of-line blocking in TSCH neighbour queues.
 *
 * With Orchestra (TSCH_WITH_LINK_SELECTOR), a packet is bound to a specific
 * (slotframe, timeslot) when it is enqueued. If that link is removed later
 * (RPL parent switch, child removed, or a scheduler changing the schedule),
 * the packet can never be sent: it stays at the head of the neighbour queue
 * forever and blocks every later packet to that neighbour.
 *
 * This process periodically inspects the queue head of every IPv6 neighbour
 * and drops packets whose link no longer exists (reporting MAC_TX_ERR to the
 * upper layer, exactly as a failed transmission). Upper layers (RPL, OTA)
 * retransmit, and the new packets are bound to a valid link.
 *
 * Relevant for the OTA scheduler too: adding/removing slotframes on
 * ota_sched_update_begin()/end() strands packets in the same way.
 */
#include "contiki.h"
#include "net/mac/tsch/tsch.h"
#include "net/ipv6/uip-ds6-nbr.h"
#include "net/queuebuf.h"
#include "lib/ringbufindex.h"
#include "sys/log.h"

#define LOG_MODULE "TSCH-WD"
#define LOG_LEVEL LOG_LEVEL_INFO

#ifdef TSCH_STALE_WATCHDOG_CONF_PERIOD
#define TSCH_STALE_WATCHDOG_PERIOD TSCH_STALE_WATCHDOG_CONF_PERIOD
#else
#define TSCH_STALE_WATCHDOG_PERIOD (2 * CLOCK_SECOND)
#endif

PROCESS(tsch_stale_watchdog_process, "TSCH stale-link watchdog");

static unsigned long dropped;

/*---------------------------------------------------------------------------*/
#if TSCH_WITH_LINK_SELECTOR
static int
link_exists(uint16_t sf_handle, uint16_t timeslot)
{
  struct tsch_slotframe *sf = tsch_schedule_get_slotframe_by_handle(sf_handle);
  struct tsch_link *l;

  if(sf == NULL) {
    return 0;
  }
  for(l = list_head(sf->links_list); l != NULL; l = list_item_next(l)) {
    /* Timeslot 0xffff is the link-selector wildcard: any Tx link in the
     * slotframe can carry the packet (see tsch_queue_get_packet_for_nbr()). */
    if((timeslot == 0xffff || l->timeslot == timeslot) &&
       (l->link_options & LINK_OPTION_TX)) {
      return 1;
    }
  }
  return 0;
}
/*---------------------------------------------------------------------------*/
static void
check_nbr(const linkaddr_t *addr)
{
  struct tsch_neighbor *n = tsch_queue_get_nbr(addr);
  struct tsch_packet *p;
  int16_t idx;
  uint16_t sf, ts;

  while(n != NULL && !tsch_is_locked()) {
    idx = ringbufindex_peek_get(&n->tx_ringbuf);
    if(idx < 0) {
      return;
    }
    p = n->tx_array[idx];
    sf = queuebuf_attr(p->qb, PACKETBUF_ATTR_TSCH_SLOTFRAME);
    ts = queuebuf_attr(p->qb, PACKETBUF_ATTR_TSCH_TIMESLOT);
    if(sf == 0xffff || link_exists(sf, ts)) {
      return;
    }
    p = tsch_queue_remove_packet_from_queue(n);
    if(p == NULL) {
      return;
    }
    dropped++;
    LOG_INFO("dropping packet bound to removed link sf=%u ts=%u (total %lu)\n",
             sf, ts, dropped);
    mac_call_sent_callback(p->sent, p->ptr, MAC_TX_ERR, p->transmissions);
    tsch_queue_free_packet(p);
  }
}
#endif /* TSCH_WITH_LINK_SELECTOR */
/*---------------------------------------------------------------------------*/
PROCESS_THREAD(tsch_stale_watchdog_process, ev, data)
{
  static struct etimer et;

  PROCESS_BEGIN();

  etimer_set(&et, TSCH_STALE_WATCHDOG_PERIOD);
  while(1) {
    PROCESS_WAIT_EVENT_UNTIL(etimer_expired(&et));
    etimer_reset(&et);
#if TSCH_WITH_LINK_SELECTOR
    {
      uip_ds6_nbr_t *nbr;
      const uip_lladdr_t *ll;

      for(nbr = uip_ds6_nbr_head(); nbr != NULL; nbr = uip_ds6_nbr_next(nbr)) {
        ll = uip_ds6_nbr_get_ll(nbr);
        if(ll != NULL) {
          check_nbr((const linkaddr_t *)ll);
        }
      }
    }
#endif
  }

  PROCESS_END();
}
/*---------------------------------------------------------------------------*/
void
tsch_stale_watchdog_init(void)
{
  process_start(&tsch_stale_watchdog_process, NULL);
}
/*---------------------------------------------------------------------------*/
