#!/usr/bin/env bash
# Lease arm: at 300 s the BR floods (Trickle, on the normal 31 schedule) a lease: switch the common cell to 11 at now + 300 s and back to 31 at switch + 5200 s; 300 s before the end the BR extends by 1800 s while DONE < 49. Firmware starts at 600 s. All nodes return to 31 at the same ASN (dyn/ota-sched-dynlease.c).
# Diagnostic arm: Orchestra (fallback off, default RPL) with the common slotframe 31 -> 11 only during the update
# (ota-sched-dyncommon.c, triggered by the same ota_sched_update_begin/end hooks v8 uses). 14400 s cap, standard logs.
# usage: run_dyn.sh SEED
set -u
SEED=$1; S=0; TAG=dyn11lease
W=/home/claude/work; SRC=$W/snap/ota-sim-0bce850; REPO=/home/claude/aykhan28/ota-tsch-scheduler
NAME=base_nofbdef_s$SEED
D=$W/iv/$TAG/$NAME; rm -rf "$D"; mkdir -p "$D"
cp -r $SRC "$D/sim"; cp $W/dyn/ota-sched-dynlease.c "$D/sim/ota-sched-dyncommon.c"; printf '\n/* diagnostic accessor for the lease arm (ota-sched-dyncommon.c) */\nuint16_t ota_root_done_count(void)\n{\n  return done_count;\n}\n' >> "$D/sim/ota.c"; sed -i "s/(CLOCK_SECOND \* 300)/(CLOCK_SECOND * 600)/" "$D/sim/project-conf.h"
sed -i "s%^void tsch_stale_watchdog_init(void);%&\nvoid dyncommon_sync_start(void);%; s%^  ota_init(node_id == BR_NODE_ID);%&\n  dyncommon_sync_start();%" "$D/sim/ota-node.c"
C="$D/sim/ota-sim.csc"
sed -i "s#<randomseed>1</randomseed>#<randomseed>$SEED</randomseed>#" "$C"
sed -i "s#TIMEOUT(25200000,#TIMEOUT(14400000,#" "$C"
# Stop 1800 s (sim) after ALL DONE even if not every END arrived (the return to 31 splits these arms; LOG 33j). ALL DONE is unaffected.
python3 -I - "$C" <<'PYEOF'
import sys
p=sys.argv[1]; s=open(p).read()
s=s.replace("var allDone = false;", "var allDone = false;\nvar leaseEnds = 0;\nvar leaseEndAt = 0;",1)
s=s.replace("  if(msg.indexOf(&quot;END v=&quot;) &gt;= 0) {", "  if(msg.indexOf(&quot;lease ends&quot;) &gt;= 0) {\n    leaseEnds++;\n    leaseEndAt = time;\n  }\n  if(msg.indexOf(&quot;END v=&quot;) &gt;= 0) {",1)
s=s.replace("  if(allDone &amp;&amp; ended &gt;= total) {", "  if(allDone &amp;&amp; ended &gt;= total &amp;&amp; leaseEnds &gt;= total &amp;&amp; time &gt; leaseEndAt + 600000000) {",1)
assert "leaseEnds &gt;= total" in s
open(p,'w').write(s)
PYEOF
sed -i "s#\$(MAKE) TARGET=cooja clean#\$(MAKE) TARGET=cooja clean CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S#" "$C"
sed -i "s#OTA_BITERR_PER_10K=0</commands>#OTA_BITERR_PER_10K=0 CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S</commands>#" "$C"
sed -i 's#^CFLAGS += \$(OTA_EXTRA_CFLAGS)#CFLAGS += $(OTA_EXTRA_CFLAGS)\nCFLAGS += -DOTA_DEFAULT_CONF_ALT_SOURCE=0#' "$D/sim/Makefile"
sed -i 's#^PROJECT_SOURCEFILES += ota.c ota-image.c ota-sched-default.c tsch-stale-watchdog.c#&\nOTA_SCHED_DYNCOMMON ?= 1\nCFLAGS += -DDYN_ANN_MARGIN=30000UL\nifeq ($(OTA_SCHED_DYNCOMMON),1)\n  PROJECT_SOURCEFILES += ota-sched-dyncommon.c\nendif#' "$D/sim/Makefile"
# keep the dyncommon log lines in the csc log too (they contain OTA-SCHED, which the OTA filter already matches)
start=$(date +%s)
/usr/lib/jvm/java-25-openjdk-amd64/bin/java -jar $W/contiki-ng/tools/cooja/build/libs/cooja.jar \
  --no-gui --contiki=$W/contiki-ng --logdir="$D/out" "$C" > "$D/cooja.stdout" 2>&1
echo "exit=$? wall=$(( $(date +%s)-start ))s" > "$D/run_meta.txt"
python3 -I $REPO/ota-sim/analyze.py "$D/out/COOJA.testlog" --csv "$D/nodes.csv" > "$D/summary.txt" 2>&1
grep -h 'ALL DONE' "$D/out/COOJA.testlog" | tail -1 >> "$D/run_meta.txt"
echo "dyncommon_switches=$(grep -c 'dyncommon: common slotframe' $D/out/COOJA.testlog) lease_ends=$(grep -c 'lease ends' $D/out/COOJA.testlog) extends=$(grep -c 'BR extends' $D/out/COOJA.testlog)" >> "$D/run_meta.txt"
P=/mnt/project-files/ota-tsch-seeds/interventions/$TAG/$NAME; mkdir -p $P
cp "$C" "$D/sim/Makefile" "$D/sim/ota-node.c" "$D/sim/ota-sched-dyncommon.c" "$D/run_meta.txt" "$D/summary.txt" "$D/nodes.csv" $P/ 2>/dev/null; gzip -c "$D/out/COOJA.testlog" > $P/COOJA.testlog.gz
