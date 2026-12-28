#ifndef PROJECT_CONF_H_
#define PROJECT_CONF_H_

/*---------------------------------------------------------------------------*/
/* Energest                                                                  */
#define ENERGEST_CONF_ON                       1
#define SIMPLE_ENERGEST_CONF_PERIOD            (CLOCK_SECOND * 60)

/*---------------------------------------------------------------------------*/
/* IPv6 / 6LoWPAN                                                            */
/* OTA chunks fit in a single 802.15.4 frame: no fragmentation needed. */
#define SICSLOWPAN_CONF_FRAG                   0
#define UIP_CONF_BUFFER_SIZE                   160
#define NBR_TABLE_CONF_MAX_NEIGHBORS           24
#define NETSTACK_MAX_ROUTE_ENTRIES             64
/* Room for burst of OTA chunks + RPL/EB control traffic. Also sets the
 * per-neighbour TSCH queue length (rounded to the next power of two). */
#define QUEUEBUF_CONF_NUM                      16

/*---------------------------------------------------------------------------*/
/* RPL. Default: RPL Classic in storing mode (Makefile OTA_RPL_STORING=1):
 * parents know their children, Orchestra rpl_storing gives parent<->child
 * cells. OTA_RPL_STORING=0 selects RPL Lite (non-storing).                  */
#if OTA_RPL_STORING
#define RPL_CONF_MOP                           RPL_MOP_STORING_NO_MULTICAST
#endif
#define RPL_CONF_OF_OCP                        RPL_OCP_MRHOF
#define RPL_CONF_WITH_PROBING                  1
#define RPL_CONF_DIO_INTERVAL_MIN              12 /* 4 s */
#define RPL_CONF_DIO_INTERVAL_DOUBLINGS        8  /* Imax ~ 17 min */

/*---------------------------------------------------------------------------*/
/* TSCH                                                                      */
#define IEEE802154_CONF_PANID                  0x81a5
#define TSCH_CONF_AUTOSTART                    0
#define TSCH_CONF_DEFAULT_HOPPING_SEQUENCE     TSCH_HOPPING_SEQUENCE_16_16
#define TSCH_CONF_MAC_MAX_FRAME_RETRIES        7
#define TSCH_CONF_KEEPALIVE_TIMEOUT            (12 * CLOCK_SECOND)
#define TSCH_CONF_MAX_KEEPALIVE_TIMEOUT        (60 * CLOCK_SECOND)
#define TSCH_CONF_EB_PERIOD                    (8 * CLOCK_SECOND)
#define TSCH_CONF_MAX_EB_PERIOD                (16 * CLOCK_SECOND)
#define TSCH_CONF_ADAPTIVE_TIMESYNC            1
/* Orchestra alone may use ~20 links; leave room for the OTA slotframe. */
#define TSCH_SCHEDULE_CONF_MAX_LINKS           48

/*---------------------------------------------------------------------------*/
/* Orchestra (baseline "normal" schedule; the OTA scheduler replaces it
 * between ANNOUNCE(UPDATE) and ANNOUNCE(END))                               */
#if OTA_RPL_STORING && OTA_SCHED_TSCH
/* OTA scheduler rule (ota-sched-tsch.c): must precede the unicast rule so it
 * can claim parent->child OTA frames for the OTA slotframe during updates;
 * it returns 0 for all other traffic. It creates no slotframe at init, so
 * the Orchestra slotframe handles become EB 0, unicast 2, common 3. */
struct orchestra_rule;
extern struct orchestra_rule ota_sched_orchestra_rule;
#define ORCHESTRA_CONF_RULES { &eb_per_time_source, \
                               &ota_sched_orchestra_rule, \
                               &unicast_per_neighbor_rpl_storing, \
                               &default_common }
#elif OTA_RPL_STORING && OTA_SCHED_V10
/* v10 (ota-sched-v10.c): the v8 rule (dedicated cells, modes 1 and 2) and
 * the LINKMODE rule (mode 2 notices -> 31 common cell) precede the unicast
 * rule; the extra-common rule follows it, so it only takes the unicast
 * frames Orchestra would put on the common cell, and precedes
 * default_common, whose handle is the extra rule's handle + 1. Neither the
 * v8 nor the LINKMODE rule creates a slotframe at init. */
struct orchestra_rule;
extern struct orchestra_rule ota_sched_orchestra_rule;
extern struct orchestra_rule ota_v10_linkmode_rule;
extern struct orchestra_rule ota_v10_rule;
#define ORCHESTRA_CONF_RULES { &eb_per_time_source, \
                               &ota_sched_orchestra_rule, \
                               &ota_v10_linkmode_rule, \
                               &unicast_per_neighbor_rpl_storing, \
                               &ota_v10_rule, \
                               &default_common }
#elif OTA_RPL_STORING
#define ORCHESTRA_CONF_RULES { &eb_per_time_source, \
                               &unicast_per_neighbor_rpl_storing, \
                               &default_common }
#else
/* Receiver-based slot per node; Tx cells towards every neighbour: also
 * works for OTA fallback sources that are not the RPL parent. */
#define ORCHESTRA_CONF_RULES { &eb_per_time_source, \
                               &unicast_per_neighbor_rpl_ns, \
                               &default_common }
#endif
#define ORCHESTRA_CONF_EBSF_PERIOD             397
#define ORCHESTRA_CONF_COMMON_SHARED_PERIOD    31
#define ORCHESTRA_CONF_UNICAST_PERIOD          17

/*---------------------------------------------------------------------------*/
/* OTA                                                                       */
/* Image size and node count come from the Makefile (OTA_IMAGE_KB, OTA_NODES) */
#define OTA_CONF_START_DELAY                   (CLOCK_SECOND * 300)

/*---------------------------------------------------------------------------*/
/* Logging                                                                   */
#define LOG_CONF_LEVEL_RPL                     LOG_LEVEL_WARN
#define LOG_CONF_LEVEL_TCPIP                   LOG_LEVEL_WARN
#define LOG_CONF_LEVEL_IPV6                    LOG_LEVEL_WARN
#define LOG_CONF_LEVEL_6LOWPAN                 LOG_LEVEL_WARN
#define LOG_CONF_LEVEL_MAC                     LOG_LEVEL_WARN
#define LOG_CONF_LEVEL_FRAMER                  LOG_LEVEL_WARN
#define TSCH_LOG_CONF_PER_SLOT                 0

#endif /* PROJECT_CONF_H_ */
