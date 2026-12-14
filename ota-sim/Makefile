CONTIKI_PROJECT = ota-node
all: $(CONTIKI_PROJECT)

CONTIKI ?= ../contiki-ng

PROJECT_SOURCEFILES += ota.c ota-image.c ota-sched-default.c tsch-stale-watchdog.c
# OTA-aware TSCH scheduler: its strong ota_sched_update_begin()/
# ota_sched_update_end() override the weak defaults in ota-sched-default.c,
# and its Orchestra rule steers parent->child OTA frames into a dedicated
# slotframe. Requires OTA_RPL_STORING=1. OTA_SCHED_TSCH=0 builds the
# unmodified Orchestra baseline.
OTA_SCHED_TSCH ?= 1

# Image size [KiB] and number of non-BR nodes the BR waits for
OTA_IMAGE_KB ?= 180
OTA_NODES ?= 49
CFLAGS += -DOTA_CONF_IMAGE_SIZE="($(OTA_IMAGE_KB)UL*1024UL)" -DOTA_CONF_EXPECTED_NODES=$(OTA_NODES)

# Fault injection: corrupt N of 10000 received DATA messages (0 = off)
OTA_BITERR_PER_10K ?= 0
CFLAGS += -DOTA_CONF_BITERR_PER_10K=$(OTA_BITERR_PER_10K)

# Orchestra unicast cells: 1 = sender-based (default), 0 = receiver-based.
# Sender-based: each node transmits only in its own cell -> an OTA burst from
# a parent does not collide with the REQ/DAO/keep-alive traffic of others.
ORCHESTRA_SENDER_BASED ?= 1
CFLAGS += -DORCHESTRA_CONF_UNICAST_SENDER_BASED=$(ORCHESTRA_SENDER_BASED)

# Extra -D flags (experiments), e.g. OTA_EXTRA_CFLAGS="-DOTA_CONF_NBR_WINDOW=1"
CFLAGS += $(OTA_EXTRA_CFLAGS)

# Network stack: TSCH + Orchestra + RPL
#   OTA_RPL_STORING=1 (default): RPL Classic, storing, Orchestra rpl_storing rule
#   OTA_RPL_STORING=0          : RPL Lite, non-storing, Orchestra rpl_ns rule
#                                (receiver-based only; set ORCHESTRA_SENDER_BASED=0)
MAKE_MAC = MAKE_MAC_TSCH
OTA_RPL_STORING ?= 1
ifeq ($(OTA_RPL_STORING),1)
  MAKE_ROUTING = MAKE_ROUTING_RPL_CLASSIC
  CFLAGS += -DOTA_RPL_STORING=1
  ifeq ($(OTA_SCHED_TSCH),1)
    PROJECT_SOURCEFILES += ota-sched-tsch.c ota-rpl-mrhof.c
    CFLAGS += -DOTA_SCHED_TSCH=1
  endif
else
  MAKE_ROUTING = MAKE_ROUTING_RPL_LITE
endif

include $(CONTIKI)/Makefile.dir-variables
MODULES += $(CONTIKI_NG_SERVICES_DIR)/orchestra
MODULES += $(CONTIKI_NG_SERVICES_DIR)/simple-energest

include $(CONTIKI)/Makefile.include
