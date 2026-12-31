#!/usr/bin/env bash
# Restarts the long queues after a machine stop. Runs whose run_meta.txt already exists under
# /mnt/project-files/ota-tsch-v10/runs are skipped by the queue scripts, so nothing is redone or lost.
# Needs the build from setup_v10.sh first if /home/claude/work is gone.
B=/mnt/project-files/ota-tsch-v10; W=/home/claude/work; mkdir -p $W
[ -x /usr/lib/jvm/java-25-openjdk-amd64/bin/java ] && [ -f $W/contiki-ng/tools/cooja/build/libs/cooja.jar ] || { echo "run setup_v10.sh first"; exit 1; }
N=${1:-2}   # workers per queue
for q in $B/queues/*.txt; do
  c=$W/run_$(basename $q); cp $q $c
  if head -1 $q | awk '{exit !(NF==6)}'; then S=queue_topo2.sh; else S=queue_topo.sh; fi
  echo "$(date -u +%H:%M:%S) resume $q with $S" >> $W/resume.log
  nohup nice bash $B/scripts/$S $c $N > /dev/null 2>&1 &
done
