# Phase 8: v7, dual orthogonal OTA channel and ID-spread OTA cells

## Summary

v7 splits OTA parents across the two channel offsets Orchestra does not use
for unicast (`ota_ch(parent) = parent_id & 1`, offsets 0 and 1) and spreads
the per-parent candidate cells by ID (`(7 id + 5 j) mod 17`). On `ota-sim.csc`
it verifies **45/49** nodes within 7200 s, the best of all OTA-aware builds
(v5 without watchdog 42/49, v6 41/49), but **49/49 is still not reached** and
the median per-node OTA time (2878 s) is close to the baseline (3028 s). All
remaining failures follow the same pattern: a child's Orchestra uplink to a
stable parent degrades (child rank rises, parent rank constant) until the
child detaches. In v7 no OTA frame uses an Orchestra unicast offset, so the
OTA cells are not the direct cause of these losses; their source is not yet
identified at slot level.

## Step 1: v6 tail failures (agy, `logs/phase8_v6_tail_analysis.json`)

Input: `logs/phase7_v6_run/COOJA.testlog` (`logs/phase7_ota_sim_v6.log` only
holds the Gradle output). Key facts verified against the raw NET lines.

- **Subtree 36 -> 45 -> 42 -> {7, 13, 25}.** Node 45 detaches first: its rank
  rises 515 -> 757 -> 975 -> 1348 between 2880 and 3000 s and becomes infinite
  at 3090 s, while its parent 36 stays at rank 384 (parent 34) throughout.
  This is the Phase 6 signature (loss on the child's Orchestra uplink to a
  stable parent). 42 then selects its own children 13, 7 and 25 as parents
  (3368–3390 s) and the subtree loops and detaches. Before that, 45 had
  stalled at 177/180 pages (from 2973 s) and 42 at 169/180 (NOTREADY towards
  45). In v6 every OTA frame uses offset 0, which no Orchestra unicast uses,
  so v6 OTA-to-OTA interference cannot corrupt the 45 -> 36 uplink directly.
- **Node 37.** An edge node with three neighbours within 50 m (19, 21, 40).
  It associates with TSCH only at ~420 s and has no neighbour in its table
  until ~3545 s; in v6 it then never obtains a preferred parent. The baseline
  shows the same late joining (update entered at 5362 s, verified at
  5885 s), v5 without watchdog at 1505 s. This is a network-formation effect
  at the edge, not OTA traffic blocking EB or DIO reception (EBs use offset 1,
  which v6 never used for OTA).

## Step 2: v7 design (`ota-sim/ota-sched-tsch.c`)

- **Dual orthogonal channel.** A parent sends all OTA frames (and installs its
  OTA TX cells) on `ota_ch(own_id) = own_id & 1`; its children install their
  OTA RX cells on `ota_ch(parent_id)`. Parent TX and child RX therefore
  always agree. Offset 0 is the common-cell offset, used by Orchestra only at
  ASN mod 31 = 0, where the common cell (TX|RX, handle 3) wins over every OTA
  cell on every node. Offset 1 is the EB offset: on the sending node the EB
  link (handle 0, TX) wins over an OTA TX cell, and an RX-only EB cell for
  the time source wins over an OTA RX cell. A compile-time check rejects a
  non-default Orchestra EB/common offset layout. `OTA_SCHED_CONF_CH` forces
  a single offset (v6 behaviour).
  Residual risk on offset 1: an OTA frame of one node can overlap an EB of
  another node within interference range (at most one EB slot per 397 slots
  per node). TSCH desynchronisations (`assoc=0` NET lines, 300–7200 s) rise
  from 263 (v6) to 377 (v7); baseline 198. This is noted, not proven to
  matter.
- **ID-spread candidates.** `cand(id, j) = (7 id + 5 j) mod 17` (v5/v6:
  `(3 id + 7 j) mod 17`); parents with consecutive IDs now start 7 slots
  apart.
- **Unchanged from v6:** at most 2 OTA TX cells per parent; per-child busy mask
  (child's own Orchestra slot plus the slots of descendants routed through
  it) with per-frame cell binding (no head-of-line stall); early RX shutdown;
  parent-loss guard; teardown in `ota_sched_update_end()`; uplink watchdog
  off; DIAG off; stock `project-conf.h`. OTA frames are traffic-driven: a
  child that has finished stops requesting, so its parent stops sending.
- Builds: default and `-DOTA_SCHED_CONF_DIAG=1 -DOTA_SCHED_CONF_CH=0` both
  0 errors, 0 warnings.

## Step 3: results

### test-small.csc (1 BR + 9 nodes, 16 KB)

| Build | Verified | BR ALL DONE | Median / max per-node OTA | Timeouts | Duty avg / max |
|---|---|---|---|---|---|
| v5 | 9/9 | 148.7 s | 66.8 / 71.9 s | 0 | 10.50 / 14.20 % |
| v6 | 9/9 | 226.5 s | 69.2 / 96.7 s | 0 | 8.01 / 10.72 % |
| **v7** | **9/9** | **132.0 s** | 68.4 / 101.8 s | **0** | 12.13 / 14.28 % |

`orch_hit=0` and `uncovered=0` in all 22 installations; both OTA offsets are
used (`ota_ch=` TX/RX pairs 0/0, 0/1, 1/0, 1/1); 0 CRC errors.

### ota-sim.csc (50 nodes, 180 KB, seed 1), bounded to 7200 s

The timeout was set to 7200 s for the run and restored to 25200 s afterwards
(the run hit the bound: no BR ALL DONE). All columns are recomputed with the
same scripts from the raw logs: verification and OTA times from the
`analyze.py` CSVs restricted to t <= 7200 s; parentless = non-root STATUS
lines without RPL parent; radio figures = Energest Rx+Tx of the 49 non-root
nodes over 300–7200 s (the baseline includes its idle time after it finished).

| Metric | Baseline | v2 | v5, watchdog off | v6 | **v7** |
|---|---|---|---|---|---|
| Verified at t <= 7200 s | **49/49** | 24/49 | 42/49 | 41/49 | **45/49** |
| BR ALL DONE | **5585.6 s** | — | — | — | — |
| Last verification | 5885.5 s | 6861.6 s | 6683.7 s | 7109.5 s | 6988.3 s |
| Median per-node OTA time (verified) | 3028 s | 845 s | **1409 s** | 2632 s | 2878 s |
| Max per-node OTA time (verified) | 5346 s | 6533 s | **2063 s** | 6777 s | 6661 s |
| Parentless STATUS lines, 1800–2400 s | 9.3 % | 40.5 % | 12.1 % | **2.4 %** | 11.3 % |
| Radio duty, 300–7200 s (Rx / Tx) | **6.35 %** (6.02 / 0.32) | 16.99 % | 8.87 % | 10.11 % | 10.37 % (10.08 / 0.29) |
| Total radio-on time, 49 nodes, 300–7200 s | **17 540 s** | 57 449 s | 29 983 s | 34 172 s | 35 071 s |
| Radio-on per node | **358 s** | 1172 s | 612 s | 697 s | 716 s |
| Request timeouts (total) | — | — | 2533 | 10 216 | 11 838 |
| Unverified nodes | — | 25 nodes | 24 26 35 39 41 44 50 | 7 13 17 18 25 37 42 45 | **5 7 13 37** |

(v2's median differs from the Phase 5 note's 855 s because it is now computed
from the CSV restricted to t <= 7200 s.)

v7 parentless share over time (600 s buckets from 0 s): 1.6, 4.3, 7.8, 11.3,
13.7, 10.4, 11.7, 9.3, 17.9, 16.7, 17.0, 12.4 %.

### v7 failures (agy, `logs/phase8_v7_agy_summary.json`; spot-checked)

| Node | Parent | Detach | Pattern | Final pages |
|---|---|---|---|---|
| 44 | 41 | 450 s | uplink loss (rank 1261 -> 1495 -> inf, parent switches 41 -> 9 -> 41), rejoins at 4200 s and verifies | 180 |
| 5 | 41 | 570 s | uplink loss: rank 1204 -> 1609 -> inf while 41 goes 658 -> 608 | < 180 |
| 7 | 42 | 1980 s | uplink loss: 831 -> 1292 -> 1666 -> inf while 42 stays 703–715 | < 180 |
| 13 | 42 | 2100 s | uplink loss: 831 -> 1292 -> 1666 -> inf while 42 stays 706–715 | < 180 |
| 37 | 40 | 4860 s | joins only at 4680 s (edge node), then uplink loss | < 180 |

7 and 13 stay parentless for the rest of the run although TSCH-associated.
Their uplinks use Orchestra offsets 2..15 (`orch_ch(42)`), which no v7 OTA
frame uses. Candidate sources not yet separated: Orchestra-to-Orchestra
collisions (17 sender-based slots shared by 50 nodes; also present in the
baseline), OTA requests and fallbacks that ride on Orchestra cells (timeouts
are 4–5 times higher than in v5 without watchdog), and EB overlap on offset 1.

## Conclusion

- Moving OTA traffic off the Orchestra unicast offsets fixed the collision
  proven in Phase 7, and using two offsets instead of one recovers four more
  nodes than v6 (45/49).
- v7 is not yet a better OTA scheme than the baseline: it does not complete,
  its median per-node time is only 5 % better, and it keeps the radio on
  twice as long. The fastest OTA-aware build remains v5 without the watchdog
  (median 1409 s), which however collapses one subtree.
- The remaining failures are uplink losses on Orchestra cells. They need the
  Phase 7 radio-medium observer on v7 around the first detachments (node 44
  at 330–450 s, node 5 at 420–570 s; both children of 41) before another
  design change.

## Recommended next step

1. Run v7 with the radio-medium observer from 300 to 600 s for nodes 41, 44,
   5 and their parents, and classify every lost uplink frame by the
   colliding transmission (Orchestra unicast, OTA request or fallback on
   Orchestra cells, OTA on offset 1 against EB, common cell).
2. Depending on the result: move OTA requests (child -> parent) into the OTA
   slotframe as well (a reverse cell per child on the parent's OTA offset),
   or rate-limit OTA retries that fall back to Orchestra cells.
