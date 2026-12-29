#!/usr/bin/env bash
# v10 control runs (run_arm.sh + start-delay arms). usage: run_ctrl.sh ARM SEED RXR TAG
# ARM: base (Orchestra, fallback off) | v8 (v10 mode 1 = v8) | m0 | full | full-have | full-rxw | full-switch | full-extra
set -u
ARM=$1; SEED=$2; RXR=$3; TAG=$4
W=/home/claude/work; REPO=/home/claude/aykhan28/ota-tsch-scheduler; SRC=$REPO/ota-sim
V10="OTA_SCHED_TSCH=0 OTA_SCHED_V10=1"
TO=14400000; SD=
case $ARM in
  base)        V="OTA_SCHED_TSCH=0 OTA_SCHED_V10=0 OTA_EXTRA_CFLAGS=-DOTA_DEFAULT_CONF_ALT_SOURCE=0";;
  v8)          V="$V10 OTA_ROOT_MODE=1";;
  m0)          V="$V10 OTA_ROOT_MODE=0";;
  full)        V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=1 OTA_V10_HAVE=1";;
  full-have)   V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=1 OTA_V10_HAVE=0";;
  full-rxw)    V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=0 OTA_V10_HAVE=1";;
  full-switch) V="$V10 OTA_ROOT_MODE=0 OTA_V10_HAVE=1";;
  full-extra)  V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=1 OTA_V10_HAVE=1 OTA_V10_EXTRA=0";;
  dx-nohave)   V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=1 OTA_V10_HAVE=0 OTA_V10_EXTRA=0";;
  switch-dbg)  V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=0 OTA_V10_HAVE=0 OTA_V10_EXTRA=0 OTA_EXTRA_CFLAGS=-DOTA_V10_LM_DEBUG=1";;
  switch-only) V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=0 OTA_V10_HAVE=0 OTA_V10_EXTRA=0";;
  noota)       V="OTA_SCHED_TSCH=0 OTA_SCHED_V10=0 OTA_EXTRA_CFLAGS=-DOTA_DEFAULT_CONF_ALT_SOURCE=0"; SD=20000; TO=3600000;;
  base-late)   V="OTA_SCHED_TSCH=0 OTA_SCHED_V10=0 OTA_EXTRA_CFLAGS=-DOTA_DEFAULT_CONF_ALT_SOURCE=0"; SD=1500;;
  fx-late)     V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=1 OTA_V10_HAVE=1 OTA_V10_EXTRA=0"; SD=1500;;
  v8-late)     V="$V10 OTA_ROOT_MODE=1"; SD=1500;;
  noota-long)  V="OTA_SCHED_TSCH=0 OTA_SCHED_V10=0 OTA_EXTRA_CFLAGS=-DOTA_DEFAULT_CONF_ALT_SOURCE=0"; SD=20000; TO=5400000;;
  fx-bo)       V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=1 OTA_V10_HAVE=1 OTA_V10_EXTRA=0 OTA_EXTRA_CFLAGS=-DOTA_V10_CONF_LM_BACKOFF=4";;
  fx-bo-late)  V="$V10 OTA_ROOT_MODE=2 OTA_V10_RXW=1 OTA_V10_HAVE=1 OTA_V10_EXTRA=0 OTA_EXTRA_CFLAGS=-DOTA_V10_CONF_LM_BACKOFF=4"; SD=1500;;
  *) echo "unknown arm $ARM"; exit 1;;
esac
NAME=${ARM}_s${SEED}_rx${RXR}
D=$W/v10runs/$TAG/$NAME; rm -rf "$D"; mkdir -p "$D"
cp -r $SRC "$D/sim"; rm -rf "$D/sim/logs-180kb" "$D/sim/build"
C="$D/sim/ota-sim.csc"
if [ -n "$SD" ]; then printf "\n#undef OTA_CONF_START_DELAY\n#define OTA_CONF_START_DELAY (CLOCK_SECOND * %s)\n" "$SD" >> "$D/sim/project-conf.h"; fi
sed -i "s#<randomseed>1</randomseed>#<randomseed>$SEED</randomseed>#" "$C"
sed -i "s#TIMEOUT(25200000,#TIMEOUT($TO,#" "$C"
sed -i "s#<success_ratio_rx>1.0</success_ratio_rx>#<success_ratio_rx>$RXR</success_ratio_rx>#" "$C"
grep -q "<success_ratio_rx>$RXR</success_ratio_rx>" "$C" || { echo "RXR not set"; exit 1; }
python3 -I - "$C" <<'PYEOF'
import sys
p=sys.argv[1]; s=open(p).read()
s=s.replace("var allDone = false;", "var allDone = false;\nvar allDoneAt = 0;",1)
s=s.replace("    allDone = true;\n", "    allDone = true;\n    allDoneAt = time;\n",1)
s=s.replace("  if(allDone &amp;&amp; ended &gt;= total) {", "  if(allDone &amp;&amp; ended &lt; total &amp;&amp; time &gt; allDoneAt + 1800000000) {\n    log.log(&quot;STOP 1800 s after ALL DONE, END seen &quot; + ended + &quot;\\n&quot;);\n    log.testOK();\n  }\n  if(allDone &amp;&amp; ended &gt;= total) {",1)
assert "allDoneAt + 1800000000" in s
open(p,'w').write(s)
PYEOF
V="CONTIKI=$W/contiki-ng $V"
sed -i "s#\$(MAKE) TARGET=cooja clean#\$(MAKE) TARGET=cooja clean $V#" "$C"
sed -i "s#OTA_BITERR_PER_10K=0</commands>#OTA_BITERR_PER_10K=0 $V</commands>#" "$C"
echo "$V start_delay=$SD" > "$D/make_vars.txt"
start=$(date +%s)
/usr/lib/jvm/java-25-openjdk-amd64/bin/java -jar $W/contiki-ng/tools/cooja/build/libs/cooja.jar \
  --no-gui --contiki=$W/contiki-ng --logdir="$D/out" "$C" > "$D/cooja.stdout" 2>&1
echo "exit=$? wall=$(( $(date +%s)-start ))s" > "$D/run_meta.txt"
python3 -I $REPO/ota-sim/analyze.py "$D/out/COOJA.testlog" --csv "$D/nodes.csv" > "$D/summary.txt" 2>&1
grep -h 'ALL DONE' "$D/out/COOJA.testlog" | tail -1 >> "$D/run_meta.txt"
L=$D/out/COOJA.testlog
echo "switch_req=$(grep -c 'ask for dedicated' $L) switched=$(grep -c 'now dedicated' $L) nack=$(grep -c 'link dropped' $L) giveup=$(grep -c 'giving up' $L)" >> "$D/run_meta.txt"
P=/mnt/project-files/ota-tsch-v10/runs/$TAG/$NAME; mkdir -p $P
cp "$C" "$D/make_vars.txt" "$D/run_meta.txt" "$D/summary.txt" "$D/nodes.csv" $P/ 2>/dev/null; gzip -c "$L" > $P/COOJA.testlog.gz
rm -rf "$D/sim"
