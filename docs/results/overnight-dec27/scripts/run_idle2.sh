#!/usr/bin/env bash
# Idle-network duty cycle (fixed 28 Dec: start delay set in project-conf.h, not as a CFLAGS redefinition): update start delayed to 3600 s, run stops at 2400 s; all log lines kept (Energest every 60 s).
# usage: run_idle.sh SCHED(0 Orch fallback off / 1 v8) SEED TAG 'SED-EXPR-on-project-conf.h'
set -u
S=$1; SEED=$2; TAG=$3; EXPR=$4
W=/home/claude/work; SRC=$W/snap/ota-sim-0bce850
[ "$S" = 0 ] && NAME=base_nofbdef_s$SEED || NAME=ota_s$SEED
D=$W/iv/idle_$TAG/$NAME; rm -rf "$D"; mkdir -p "$D"
cp -r $SRC "$D/sim"
C="$D/sim/ota-sim.csc"
sed -i "s#<randomseed>1</randomseed>#<randomseed>$SEED</randomseed>#" "$C"
sed -i "s#TIMEOUT(25200000,#TIMEOUT(2400000,#" "$C"
sed -i "s#\$(MAKE) TARGET=cooja clean#\$(MAKE) TARGET=cooja clean CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S#" "$C"
sed -i "s#OTA_BITERR_PER_10K=0</commands>#OTA_BITERR_PER_10K=0 CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S</commands>#" "$C"
sed -i 's#if(false || msg.indexOf(&quot;OTA&quot;) &gt;= 0#if(true || msg.indexOf(\&quot;OTA\&quot;) \&gt;= 0#' "$C"
[ "$S" = 0 ] && sed -i 's#^CFLAGS += \$(OTA_EXTRA_CFLAGS)#CFLAGS += $(OTA_EXTRA_CFLAGS)\nCFLAGS += -DOTA_DEFAULT_CONF_ALT_SOURCE=0#' "$D/sim/Makefile"
sed -i 's#(CLOCK_SECOND \* 300)#(CLOCK_SECOND * 3600)#' "$D/sim/project-conf.h"
cp "$D/sim/project-conf.h" "$D/project-conf.orig.h"; sed -i "$EXPR" "$D/sim/project-conf.h"; diff "$D/project-conf.orig.h" "$D/sim/project-conf.h" > "$D/conf.diff"
{ grep -c 'if(true ||' "$C"; grep -c 'START_DELAY.*3600' "$D/sim/project-conf.h"; } > "$D/edits.txt"
start=$(date +%s)
/usr/lib/jvm/java-25-openjdk-amd64/bin/java -jar $W/contiki-ng/tools/cooja/build/libs/cooja.jar \
  --no-gui --contiki=$W/contiki-ng --logdir="$D/out" "$C" > "$D/cooja.stdout" 2>&1
echo "exit=$? wall=$(( $(date +%s)-start ))s" > "$D/run_meta.txt"
echo "update_started=$(grep -c 'UPDATE v=' $D/out/COOJA.testlog)" >> "$D/run_meta.txt"
P=/mnt/project-files/ota-tsch-seeds/interventions/idle_$TAG/$NAME; mkdir -p $P
cp "$C" "$D/sim/Makefile" "$D/sim/project-conf.h" "$D/conf.diff" "$D/run_meta.txt" "$D/edits.txt" $P/ 2>/dev/null; grep -P 'Energest|NET ' "$D/out/COOJA.testlog" | gzip -c > $P/energest_and_net.log.gz
