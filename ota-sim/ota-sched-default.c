/*
 * Weak default scheduler hooks: log only, keep the normal schedule.
 * Override by linking a file that defines the same functions.
 */
#include "ota-sched.h"
#include "sys/log.h"

#define LOG_MODULE "OTA-SCHED"
#define LOG_LEVEL LOG_LEVEL_INFO

/*---------------------------------------------------------------------------*/
__attribute__((weak)) void
ota_sched_update_begin(const ota_info_t *info)
{
  LOG_INFO("enter update mode (v%u, %u pages) - default hook, schedule unchanged\n",
           info->version, info->num_pages);
}
/*---------------------------------------------------------------------------*/
__attribute__((weak)) void
ota_sched_update_end(const ota_info_t *info, uint8_t image_ok)
{
  LOG_INFO("leave update mode (v%u, image %s) - default hook, schedule unchanged\n",
           info->version, image_ok ? "ok" : "MISSING");
}
/*---------------------------------------------------------------------------*/
/* OTA_DEFAULT_CONF_ALT_SOURCE=0 keeps the client on its RPL preferred parent
 * (no fallback to non-parent neighbours) without a scheduler, so the stock
 * Orchestra baseline can be run with the same client rule as OTA-TSCH.
 * The default (1) is the original baseline behaviour. */
#ifndef OTA_DEFAULT_CONF_ALT_SOURCE
#define OTA_DEFAULT_CONF_ALT_SOURCE 1
#endif

__attribute__((weak)) uint8_t
ota_sched_alt_source_allowed(void)
{
  return OTA_DEFAULT_CONF_ALT_SOURCE;
}
/*---------------------------------------------------------------------------*/
__attribute__((weak)) void
ota_sched_rx_window(uint8_t on)
{
  (void)on;
}
/*---------------------------------------------------------------------------*/
