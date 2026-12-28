/*
 * Interface between the OTA dissemination module and the TSCH scheduler.
 *
 * The scheduler (implemented separately) provides strong definitions of
 * these two functions. ota-sched-default.c contains weak no-op versions
 * that only log, so the simulation runs without the scheduler.
 *
 * Both hooks are called from process context (tcpip / OTA processes).
 */
#ifndef OTA_SCHED_H_
#define OTA_SCHED_H_

#include "ota.h"

/* ANNOUNCE(UPDATE) received for a new version (BR: when the update starts).
 * Switch from the normal schedule to the firmware-update schedule here. */
void ota_sched_update_begin(const ota_info_t *info);

/* ANNOUNCE(END) received. Restore the normal schedule/configuration.
 * image_ok != 0 if this node holds a verified copy of the image. */
void ota_sched_update_end(const ota_info_t *info, uint8_t image_ok);

/* Asked by the OTA client before it falls back from the RPL preferred parent
 * to another neighbour (alternative source) or picks a neighbour while it has
 * no parent. Return 0 to keep requesting from the parent only. The default
 * hook returns 1 (unchanged client behaviour). */
uint8_t ota_sched_alt_source_allowed(void);

/* v9a / v10 part "RX window": the OTA client tells the scheduler whether a
 * page request is outstanding (1) or not (0). The default hook ignores it. */
void ota_sched_rx_window(uint8_t on);

#endif /* OTA_SCHED_H_ */
