#!/usr/bin/env bash
# Extra-common arm: Orchestra (fallback off) keeps the 31 common cell; during the update each node adds an extra shared 11-slot common slotframe (begin/END hooks, as v8); unicast common traffic takes whichever cell comes first; broadcasts stay on 31 (dyn/ota-sched-addcommon.c).
# Diagnostic arm: Orchestra (fallback off, default RPL) with the common slotframe 31 -> 11 only during the update
# (ota-sched-dyncommon.c, triggered by the same ota_sched_update_begin/end hooks v8 uses). 14400 s cap, standard logs.
# usage: run_dyn.sh SEED
set -u
SEED=$1; S=0; TAG=addc11
W=/home/claude/work; SRC=$W/snap/ota-sim-0bce850; REPO=/home/claude/aykhan28/ota-tsch-scheduler
NAME=base_nofbdef_s$SEED
D=$W/iv/$TAG/$NAME; rm -rf "$D"; mkdir -p "$D"
cp -r $SRC "$D/sim"; cp $W/dyn/ota-sched-addcommon.c "$D/sim/"
python3 -I - "$D/sim/project-conf.h" <<'PYEOF2'
import sys
p=sys.argv[1]; s=open(p).read()
old="#elif OTA_RPL_STORING\n#define ORCHESTRA_CONF_RULES { &eb_per_time_source, \\\n                               &unicast_per_neighbor_rpl_storing, \\\n                               &default_common }"
assert old in s
s=s.replace(old,"#elif OTA_RPL_STORING\n/* addcommon arm (diagnostic) */\nstruct orchestra_rule;\nextern struct orchestra_rule addcommon_rule;\n#define ORCHESTRA_CONF_RULES { &eb_per_time_source, \\\n                               &unicast_per_neighbor_rpl_storing, \\\n                               &addcommon_rule, \\\n                               &default_common }")
open(p,'w').write(s)
PYEOF2
C="$D/sim/ota-sim.csc"
sed -i "s#<randomseed>1</randomseed>#<randomseed>$SEED</randomseed>#" "$C"
sed -i "s#TIMEOUT(25200000,#TIMEOUT(14400000,#" "$C"
# Stop 1800 s (sim) after ALL DONE even if not every END arrived (the return to 31 splits these arms; LOG 33j). ALL DONE is unaffected.
python3 -I - "$C" <<'PYEOF'
import sys
p=sys.argv[1]; s=open(p).read()
s=s.replace("var allDone = false;", "var allDone = false;\nvar allDoneAt = 0;",1)
s=s.replace("    allDone = true;\n", "    allDone = true;\n    allDoneAt = time;\n",1)
s=s.replace("  if(allDone &amp;&amp; ended &gt;= total) {", "  if(allDone &amp;&amp; ended &lt; total &amp;&amp; time &gt; allDoneAt + 1800000000) {\n    log.log(&quot;STOP 1800 s after ALL DONE, END seen &quot; + ended + &quot;\\n&quot;);\n    log.testOK();\n  }\n  if(allDone &amp;&amp; ended &gt;= total) {",1)
assert "allDoneAt + 1800000000" in s
open(p,'w').write(s)
PYEOF
sed -i "s#\$(MAKE) TARGET=cooja clean#\$(MAKE) TARGET=cooja clean CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S#" "$C"
sed -i "s#OTA_BITERR_PER_10K=0</commands>#OTA_BITERR_PER_10K=0 CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=$S</commands>#" "$C"
sed -i 's#^CFLAGS += \$(OTA_EXTRA_CFLAGS)#CFLAGS += $(OTA_EXTRA_CFLAGS)\nCFLAGS += -DOTA_DEFAULT_CONF_ALT_SOURCE=0#' "$D/sim/Makefile"
sed -i 's#^PROJECT_SOURCEFILES += ota.c ota-image.c ota-sched-default.c tsch-stale-watchdog.c#&\nPROJECT_SOURCEFILES += ota-sched-addcommon.c#' "$D/sim/Makefile"
# keep the dyncommon log lines in the csc log too (they contain OTA-SCHED, which the OTA filter already matches)
start=$(date +%s)
/usr/lib/jvm/java-25-openjdk-amd64/bin/java -jar $W/contiki-ng/tools/cooja/build/libs/cooja.jar \
  --no-gui --contiki=$W/contiki-ng --logdir="$D/out" "$C" > "$D/cooja.stdout" 2>&1
echo "exit=$? wall=$(( $(date +%s)-start ))s" > "$D/run_meta.txt"
python3 -I $REPO/ota-sim/analyze.py "$D/out/COOJA.testlog" --csv "$D/nodes.csv" > "$D/summary.txt" 2>&1
grep -h 'ALL DONE' "$D/out/COOJA.testlog" | tail -1 >> "$D/run_meta.txt"
echo "addcommon_added=$(grep -c 'extra common slotframe .* added' $D/out/COOJA.testlog) removed=$(grep -c 'extra common slotframe removed' $D/out/COOJA.testlog)" >> "$D/run_meta.txt"
P=/mnt/project-files/ota-tsch-seeds/interventions/$TAG/$NAME; mkdir -p $P
cp "$C" "$D/sim/Makefile" "$D/sim/project-conf.h" "$D/sim/ota-sched-addcommon.c" "$D/run_meta.txt" "$D/summary.txt" "$D/nodes.csv" $P/ 2>/dev/null; gzip -c "$D/out/COOJA.testlog" > $P/COOJA.testlog.gz
