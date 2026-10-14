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

#endif /* OTA_SCHED_H_ */
