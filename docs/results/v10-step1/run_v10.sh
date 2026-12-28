#!/usr/bin/env bash
# v10 run: ota-sim from the local v10 branch, OTA_SCHED_TSCH=0 OTA_SCHED_V10=1, BR mode MODE.
# Same simulation setup as the overnight arms (14400 s cap, stop 1800 s after ALL DONE if END is missing).
# usage: run_v10.sh SEED MODE TAG [EXTRA_MAKE_VARS]
# env RXR=<0..1>: UDGM success_ratio_rx (lossy channel; default 1.0 = lossless)
set -u
SEED=$1; MODE=$2; TAG=$3; EXTRA=${4:-}
W=/home/claude/work; REPO=/home/claude/aykhan28/ota-tsch-scheduler; SRC=$REPO/ota-sim
RXR=${RXR:-1.0}
NAME=v10m${MODE}_s$SEED; [ "$RXR" != "1.0" ] && NAME=${NAME}_rx$RXR
D=$W/v10runs/$TAG/$NAME; rm -rf "$D"; mkdir -p "$D"
cp -r $SRC "$D/sim"; rm -rf "$D/sim/logs-180kb"
C="$D/sim/ota-sim.csc"
sed -i "s#<randomseed>1</randomseed>#<randomseed>$SEED</randomseed>#" "$C"
sed -i "s#TIMEOUT(25200000,#TIMEOUT(14400000,#" "$C"
sed -i "s#<success_ratio_rx>1.0</success_ratio_rx>#<success_ratio_rx>$RXR</success_ratio_rx>#" "$C"; grep -q "<success_ratio_rx>$RXR</success_ratio_rx>" "$C" || { echo "RXR not set"; exit 1; }
python3 -I - "$C" <<'PYEOF'
import sys
p=sys.argv[1]; s=open(p).read()
s=s.replace("var allDone = false;", "var allDone = false;\nvar allDoneAt = 0;",1)
s=s.replace("    allDone = true;\n", "    allDone = true;\n    allDoneAt = time;\n",1)
s=s.replace("  if(allDone &amp;&amp; ended &gt;= total) {", "  if(allDone &amp;&amp; ended &lt; total &amp;&amp; time &gt; allDoneAt + 1800000000) {\n    log.log(&quot;STOP 1800 s after ALL DONE, END seen &quot; + ended + &quot;\\n&quot;);\n    log.testOK();\n  }\n  if(allDone &amp;&amp; ended &gt;= total) {",1)
assert "allDoneAt + 1800000000" in s
open(p,'w').write(s)
PYEOF
V="CONTIKI=$W/contiki-ng OTA_SCHED_TSCH=0 OTA_SCHED_V10=1 OTA_ROOT_MODE=$MODE $EXTRA"
sed -i "s#\$(MAKE) TARGET=cooja clean#\$(MAKE) TARGET=cooja clean $V#" "$C"
sed -i "s#OTA_BITERR_PER_10K=0</commands>#OTA_BITERR_PER_10K=0 $V</commands>#" "$C"
start=$(date +%s)
/usr/lib/jvm/java-25-openjdk-amd64/bin/java -jar $W/contiki-ng/tools/cooja/build/libs/cooja.jar \
  --no-gui --contiki=$W/contiki-ng --logdir="$D/out" "$C" > "$D/cooja.stdout" 2>&1
echo "exit=$? wall=$(( $(date +%s)-start ))s" > "$D/run_meta.txt"
python3 -I $REPO/ota-sim/analyze.py "$D/out/COOJA.testlog" --csv "$D/nodes.csv" > "$D/summary.txt" 2>&1
grep -h 'ALL DONE' "$D/out/COOJA.testlog" | tail -1 >> "$D/run_meta.txt"
echo "extra_added=$(grep -c 'v10: extra common slotframe .* added' $D/out/COOJA.testlog) removed=$(grep -c 'v10: extra common slotframe removed' $D/out/COOJA.testlog) mode_warn=$(grep -c 'not implemented yet' $D/out/COOJA.testlog)" >> "$D/run_meta.txt"
P=/mnt/project-files/ota-tsch-v10/runs/$TAG/$NAME; mkdir -p $P
cp "$C" "$D/sim/Makefile" "$D/sim/project-conf.h" "$D/run_meta.txt" "$D/summary.txt" "$D/nodes.csv" $P/ 2>/dev/null; gzip -c "$D/out/COOJA.testlog" > $P/COOJA.testlog.gz
