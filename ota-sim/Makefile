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
# OTA_SCHED_V10=1 (with OTA_SCHED_TSCH=0) builds v10 (ota-sched-v10.c).
OTA_SCHED_V10 ?= 0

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
  ifeq ($(OTA_SCHED_V10),1)
    # v10 (ota-sched-v10.c) replaces v8; set OTA_SCHED_TSCH=0 with it.
    ifeq ($(OTA_SCHED_TSCH),1)
      $(error OTA_SCHED_V10=1 needs OTA_SCHED_TSCH=0)
    endif
    PROJECT_SOURCEFILES += ota-sched-v10.c ota-sched-v10-v8.c
    # mode 2 counts MAC transmissions per OTA DATA frame (ota-sched-v10.c)
    LDFLAGS += -Wl,--wrap=link_stats_packet_sent
    CFLAGS += -DOTA_SCHED_V10=1
    # Schedule mode the BR announces (operator's choice, OTA_MODE_* in ota-msg.h)
    OTA_ROOT_MODE ?= 0
    CFLAGS += -DOTA_CONF_ROOT_MODE=$(OTA_ROOT_MODE)
    # v10 parts for the ablation: v9a RX window, Trickle page announcement
    OTA_V10_RXW ?= 0
    OTA_V10_HAVE ?= 0
    OTA_V10_EXTRA ?= 1
    CFLAGS += -DOTA_V10_CONF_RXW=$(OTA_V10_RXW) -DOTA_CONF_TRICKLE_HAVE=$(OTA_V10_HAVE) -DOTA_V10_CONF_EXTRA=$(OTA_V10_EXTRA)
  endif
  ifeq ($(OTA_SCHED_TSCH),1)
    PROJECT_SOURCEFILES += ota-sched-tsch.c
    CFLAGS += -DOTA_SCHED_TSCH=1
  endif
else
  MAKE_ROUTING = MAKE_ROUTING_RPL_LITE
endif

include $(CONTIKI)/Makefile.dir-variables
MODULES += $(CONTIKI_NG_SERVICES_DIR)/orchestra
MODULES += $(CONTIKI_NG_SERVICES_DIR)/simple-energest

include $(CONTIKI)/Makefile.include
