# Overnight experiments, 27-28 Dec 2026 (diagnostic arms, not part of the scheduler)

All results here come from one scenario on a lossless radio channel; they have not been checked on a lossy channel or another topology.

Scenario for every arm: Cooja, 50 nodes (1 BR), lossless UDGM, 180 KB image, RPL Classic storing, default RPL settings unless stated, seeds 1-20, 14400 s cap. All arms build on the 0bce850 snapshot (ota-sim at commit 0bce850). The baseline is Orchestra with the OTA client's fallback to non-parent sources turned off (OTA_DEFAULT_CONF_ALT_SOURCE=0), as in baseline-no-fallback-default.

`SUMMARY_TABLE.md` compares all arms (completion, median / mean / 90th-percentile ALL DONE, per-node radio until the node's own image is verified, END spread, ratios against v8). It is produced by `scripts/final_table.py`.

| Directory in runs/ | Arm |
|---|---|
| v9a | v8 + RX window only while a page request is outstanding (`arms/v9a.diff`) |
| v9b | v9a + TX cells kept where v8 puts them; only RX links follow the request (`arms/v9b.diff`, `arms/v9b_vs_v9a.diff`) |
| addc11 | Orchestra keeps the 31-slot common cell; during the update each node adds an extra shared 11-slot common slotframe (`arms/ota-sched-addcommon.c`) |
| dyn11 | common slotframe 31 -> 11 during the update, switched per node (`arms/ota-sched-dyncommon.c`) |
| dyn11sync | same, all nodes switch at a fixed ASN (oracle start time) |
| dyn11ann / dyn11ann300 | the BR floods the switch ASN first (60 s / 300 s margin), firmware starts after it (`arms/ota-sched-dynann.c`) |
| dyn11lease | the BR floods switch and return ASN (lease 5200 s, extended by 1800 s while DONE < 49) (`arms/ota-sched-dynlease.c`) |
| cs11-base | Orchestra with ORCHESTRA_CONF_COMMON_SHARED_PERIOD 11 permanently |
| dio4-base, dio4-ota | RPL_CONF_DIO_INTERVAL_DOUBLINGS 4 (DIO interval cap ~65 s), Orchestra and v8 |
| idle_default.*, idle_cs11.* | no update (start delayed to 3600 s, run stops at 2400 s): radio duty cycle of the idle network (`scripts/idle_duty.py`) |

Each `runs/<arm>/sN.summary.txt` is the run's run_meta.txt followed by analyze.py's summary. Raw Cooja logs and per-node CSVs are not included (about 3 GB). Notes on timing: in the announce and lease arms the firmware starts 60 s / 300 s later than in the other arms, and that margin is not included in ALL DONE; some later runs of the temporary-switch arms stop 1800 s after ALL DONE, so their END spread is a lower bound.
