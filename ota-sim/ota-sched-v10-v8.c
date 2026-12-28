/*
 * v10: the v8 scheduler (ota-sched-tsch.c) built as a part of v10, for
 * OTA_MODE_DEDICATED (all links) and OTA_MODE_MIXED (switched links only).
 * The hooks are renamed so that ota-sched-v10.c owns the real ones, and
 * OTA_V8_HOOKS lets v10 decide per link whether the dedicated cells are used.
 */
#define ota_sched_update_begin       ota_v8_update_begin
#define ota_sched_update_end         ota_v8_update_end
#define ota_sched_alt_source_allowed ota_v8_alt_source_allowed
#define OTA_V8_HOOKS 1
#include "ota-sched-tsch.c"
