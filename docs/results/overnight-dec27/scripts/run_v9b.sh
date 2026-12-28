#!/usr/bin/env bash
# v9b run (v9a + TX cells kept where v8 puts them, only RX links follow the request state; v9b/v9b.diff) on the 0bce850 snapshot, standard logs, 14400 s cap.
# usage: run_iv.sh SCHED(0=Orchestra fallback off,1=v8) SEED TAG 'SED-EXPR-on-project-conf.h'
set -u
S=$1; SEED=$2; TAG=$3; EXPR=$4
W=/home/claude/work; SRC=$W/v9b/src; REPO=/home/claude/aykhan28/ota-tsch-scheduler
[ "$S" = 0 ] && NAME=base_nofbdef_s$SEED || NAME=ota_s$SEED
D=$W/iv/$TAG/$NAME; rm -rf "$D"; mkdir -p "$D"
cp -r $SRC "$D/sim"
C="$D/sim/ota-sim.csc"
sed -i "s#<randomseed>1</randomseed>#<randomseed>$SEED</randomseed>#" "$C"
sed -i "s#TIMEOUT(25200000,#TIMEOUT(14400000,#" "$C"
sed -i "s#\$(MAKE) TARGET=cooja clean#\$(MAKE) TARGET=cooja clean CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S#" "$C"
sed -i "s#OTA_BITERR_PER_10K=0</commands>#OTA_BITERR_PER_10K=0 CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S</commands>#" "$C"
[ "$S" = 0 ] && sed -i 's#^CFLAGS += \$(OTA_EXTRA_CFLAGS)#CFLAGS += $(OTA_EXTRA_CFLAGS)\nCFLAGS += -DOTA_DEFAULT_CONF_ALT_SOURCE=0#' "$D/sim/Makefile"
cp "$D/sim/project-conf.h" "$D/project-conf.orig.h"
sed -i "$EXPR" "$D/sim/project-conf.h"
diff "$D/project-conf.orig.h" "$D/sim/project-conf.h" > "$D/conf.diff"
start=$(date +%s)
/usr/lib/jvm/java-25-openjdk-amd64/bin/java -jar $W/contiki-ng/tools/cooja/build/libs/cooja.jar \
  --no-gui --contiki=$W/contiki-ng --logdir="$D/out" "$C" > "$D/cooja.stdout" 2>&1
echo "exit=$? wall=$(( $(date +%s)-start ))s" > "$D/run_meta.txt"
python3 -I $REPO/ota-sim/analyze.py "$D/out/COOJA.testlog" --csv "$D/nodes.csv" > "$D/summary.txt" 2>&1
grep -h 'ALL DONE' "$D/out/COOJA.testlog" | tail -1 >> "$D/run_meta.txt"
P=/mnt/project-files/ota-tsch-seeds/interventions/$TAG/$NAME; mkdir -p $P
cp $W/v9b/v9b.diff $W/v9b/v9b_vs_v9a.diff $P/; cp "$C" "$D/sim/Makefile" "$D/sim/project-conf.h" "$D/conf.diff" "$D/run_meta.txt" "$D/summary.txt" "$D/nodes.csv" $P/ 2>/dev/null; gzip -c "$D/out/COOJA.testlog" > $P/COOJA.testlog.gz
