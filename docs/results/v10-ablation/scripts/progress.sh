#!/usr/bin/env bash
# Writes PROGRESS.md: for every queue list in queues/, how many runs have a saved run_meta.txt
# (finished and copied to /mnt/project-files), which are missing. Safe to run any time.
B=/mnt/project-files/ota-tsch-v10; O=$B/PROGRESS.md
{ echo "# Koşu ilerlemesi ($(date -u '+%Y-%m-%d %H:%M UTC'))"; echo
  echo "Bitti = sonucu ve logu runs/ altına kaydedildi. Yeniden başlatma: bash scripts/resume.sh"; echo
  for q in $B/queues/*.txt; do
    n=0; d=0; miss=""
    while read -r a s r tag t st; do
      [ -z "$a" ] && continue; n=$((n+1))
      if [ -n "$st" ]; then p=$B/runs/$tag/${t}_${a}_s${s}_rx${r}_st${st}; else p=$B/runs/$tag/${t}_${a}_s${s}_rx${r}; fi
      if [ -f $p/run_meta.txt ]; then d=$((d+1)); else miss="$miss $t/$a/s$s"; fi
    done < $q
    echo "- **$(basename $q .txt):** $d/$n bitti${miss:+; eksik:$miss}"
  done; } > $O
