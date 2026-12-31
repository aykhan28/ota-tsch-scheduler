#!/usr/bin/env bash
# Queue runner: N workers take lines "ARM SEED RXR TAG TOPO" from QUEUE (flock); a run whose
# persistent run_meta.txt exists is skipped, so the queue can be restarted after a machine stop.
# usage: queue_topo2.sh QUEUE N   (lines: ARM SEED RXR TAG TOPO START)
Q=$1; N=${2:-4}
worker() {
  while true; do
    line=$(flock "$Q.lock" sh -c 'l=$(head -1 "$0"); [ -n "$l" ] && sed -i 1d "$0"; echo "$l"' "$Q")
    [ -z "$line" ] && break
    set -- $line
    P=/mnt/project-files/ota-tsch-v10/runs/$4/${5}_${1}_s${2}_rx${3}_st${6}
    [ -f "$P/run_meta.txt" ] && continue
    echo "$(date -u +%H:%M:%S) start $line" >> "$Q.log"
    bash /mnt/project-files/ota-tsch-v10/scripts/run_topo2.sh $line
    echo "$(date -u +%H:%M:%S) done  $line" >> "$Q.log"
  done
}
for i in $(seq 1 $N); do worker & done
wait
