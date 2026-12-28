#!/usr/bin/env bash
# Queue runner: pops the first line of QUEUEFILE whenever fewer than 4 Cooja run; the file may be edited (reordered) while it runs.
# usage: sched_q.sh QUEUEFILE   (stops when the file is empty)
Q=$1
while :; do
  while [ "$(pgrep -fc cooja.jar)" -ge 4 ]; do sleep 10; done
  L=$(flock "$Q.lock" sh -c "head -1 '$Q'; sed -i 1d '$Q'")
  if [ -z "$L" ]; then
    [ -s "$Q" ] && continue
    break
  fi
  echo "$(date -u +%H:%M:%S) start: $L"
  nohup bash -c "$L" > /dev/null 2>&1 &
  sleep 20
done
echo "$(date -u +%H:%M:%S) queue empty"
