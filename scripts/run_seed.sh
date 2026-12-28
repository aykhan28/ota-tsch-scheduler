#!/usr/bin/env bash
# Run one ota-sim benchmark seed without touching the tracked files.
# usage: scripts/run_seed.sh OTA_SCHED_TSCH(0|1) SEED OUT_DIR [CONTIKI_DIR]
# Copies ota-sim/ to OUT_DIR/sim, sets <randomseed>, caps the run at 14400 s,
# appends CONTIKI=... OTA_SCHED_TSCH=... to both make lines, runs Cooja
# headless and writes OUT_DIR/summary.txt and OUT_DIR/nodes.csv.
# EXTRA_CFLAGS (optional) is appended to the copy's Makefile, e.g.
#   EXTRA_CFLAGS=-DRPL_CONF_MAX_RANKINC=0 scripts/run_seed.sh 0 3 out/base_s3
set -u
S=$1; SEED=$2; D=$(realpath -m "$3")
REPO=$(cd "$(dirname "$0")/.." && pwd)
CONTIKI=$(realpath "${4:-$REPO/contiki-ng}")
JAVA=${JAVA:-java}
rm -rf "$D"; mkdir -p "$D"
cp -r "$REPO/ota-sim" "$D/sim"; rm -rf "$D/sim/logs-180kb" "$D/sim/build"
C="$D/sim/ota-sim.csc"
sed -i "s#<randomseed>1</randomseed>#<randomseed>$SEED</randomseed>#" "$C"
sed -i "s#TIMEOUT(25200000,#TIMEOUT(14400000,#" "$C"
sed -i "s#\$(MAKE) TARGET=cooja clean#\$(MAKE) TARGET=cooja clean CONTIKI=$CONTIKI OTA_SCHED_TSCH=$S#" "$C"
[ -n "${EXTRA_CFLAGS:-}" ] && sed -i "s#^CFLAGS += \$(OTA_EXTRA_CFLAGS)#&\nCFLAGS += $EXTRA_CFLAGS#" "$D/sim/Makefile"
sed -i "s#OTA_BITERR_PER_10K=0</commands>#OTA_BITERR_PER_10K=0 CONTIKI=$CONTIKI OTA_SCHED_TSCH=$S</commands>#" "$C"
"$JAVA" -jar "$CONTIKI/tools/cooja/build/libs/cooja.jar" \
  --no-gui --contiki="$CONTIKI" --logdir="$D/out" "$C" > "$D/cooja.stdout" 2>&1
python3 "$REPO/ota-sim/analyze.py" "$D/out/COOJA.testlog" --csv "$D/nodes.csv" > "$D/summary.txt"
