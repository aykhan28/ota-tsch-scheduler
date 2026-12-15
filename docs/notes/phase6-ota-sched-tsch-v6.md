# Phase 6: v5 without the uplink watchdog (single-variable ablation)

## Summary

Disabling only the v2 uplink watchdog (which cleared
`orchestra_parent_knows_us`) removes the network-wide collapse seen in
v2–v5: 42/49 nodes verify (v5: 8/49), parentless STATUS lines drop from 73 %
to 12 %, and radio duty drops from 40.0 % to 8.9 %. The watchdog is therefore
the dominant cause of the v2–v5 collapse.

It is not the only cause. A single seven-node subtree (35, 24, 41, 26, 50, 39,
44, all below node 9) detaches at 870–1060 s and never recovers, so the run
neither reaches 49/49 nor exceeds the 15 % parentless threshold. Neither
Case A (49/49) nor Case B (parentless > 15 %) of the Phase 6 plan applies
cleanly; the residual failure was diagnosed with link-level instrumentation
(below). Its trigger is a link-layer loss on one child-to-parent uplink cell;
the exact colliding frame is not yet proven.

## Change

`ota-sim/ota-sched-tsch.c`

- `OTA_ENABLE_UPLINK_WATCHDOG` (default `0`): the watchdog function, its
  state, its call in `refresh()` and its reset in `ota_sched_update_begin()`
  are compiled out. `-DOTA_ENABLE_UPLINK_WATCHDOG=1` restores v5 exactly.
- `OTA_SCHED_CONF_DIAG` (default `0`): read-only diagnostics. Every 30 s each
  node in update mode logs
  `DIAG par=<preferred parent> etx=<link_stats etx, 128 = 1.0> fresh= rssi=
  q=<TSCH queue to parent> knows_us=<orchestra_parent_knows_us> pages=
  orch_children=[...]` (the children whose Orchestra unicast slots this node
  listens to).

`project-conf.h` is stock; the v5 aligned (L = 17), zero-preemption OTA
schedule is unchanged. Both build variants compile with 0 errors and
0 warnings.

## Method

- `ota-sim.csc` (50 nodes, 180 KB, seed 1). The simulation timeout was set
  to 7200 s for the runs and restored to 25200 s afterwards.
- Run 1: default build (watchdog off, DIAG off).
- Run 2: same build plus `OTA_EXTRA_CFLAGS=-DOTA_SCHED_CONF_DIAG=1`, added
  temporarily to the Cooja make command. Run 2 reproduces run 1 exactly (same
  42 verified nodes, same OTA times, same parent-loss times), so the
  diagnostics do not perturb the run.
- Metrics as in Phase 5: t <= 7200 s; parentless = share of non-root STATUS
  lines with `rplpar=(NULL)`; radio duty = Energest Rx+Tx of the 49 non-root
  nodes over 300–7200 s. The metric script reproduces the Phase 5 v5 values
  (1133 watchdog firings, 73.5 % parentless, 40.03 % duty) from the Phase 5 log.

## Results (ota-sim.csc, bounded to 7200 s)

| Metric | Baseline | v5 | **v5, watchdog off** |
|---|---|---|---|
| Verified at t <= 7200 s | 49/49 | 8/49 | **42/49** |
| BR ALL DONE | 5585.6 s | — | — (7 nodes missing) |
| Median per-node OTA time (verified) | 3028 s | 1321 s | **1409 s** |
| Max per-node OTA time (verified) | — | 1331 s | 2063 s |
| Last verification | — | — | 6683.7 s (node 10) |
| Parentless STATUS lines, 1800–2400 s | 9 % | 73 % | **12.1 %** |
| Radio duty 300–7200 s (Rx / Tx) | 6.35 % (6.02 / 0.32) | 40.03 % (39.86 / 0.17) | **8.87 % (8.62 / 0.25)** |
| Uplink-watchdog firings | — | 1133 | 0 |
| Request timeouts (total) | — | 11 * | 2533 |

\* v5 timeouts are low because most nodes stopped requesting while parentless.

Time series (non-root STATUS lines, 600 s buckets):

| t [s] | 0 | 600 | 1200 | 1800 | 2400–7200 |
|---|---|---|---|---|---|
| parentless, v5 | 5 % | 41 % | 62 % | 74 % | 70–75 % |
| parentless, v5 watchdog off | 0 % | 5.7 % | 12.1 % | 12.1 % | 8–11 % |
| mean pages, v5 watchdog off | 14 | 54 | 111 | 147 | 159–161 |

Nodes 2 and 10 are a weakly connected edge pair that joins late in every
build (baseline: 4389 s; here: 6363 s through node 26, then 270 s to verify).

Unverified nodes: 24, 26, 35, 39, 41, 44, 50 (stalled at 34–56 of 180 pages).

## Residual failure: the node-35 subtree

### Topology before the failure (600–780 s)

`1 -> 9 -> 35 -> {24, 41}`, `24 -> {26, 50}`, `26 -> 39`, `41 -> 44`.
All seven unverified nodes form exactly the subtree below node 9 -> 35.

### Trigger: loss on the 35 -> 9 uplink cell

DIAG at node 35 (preferred parent 9, 17 m away):

| t [s] | etx | rssi | q | knows_us | rank (NET) |
|---|---|---|---|---|---|
| 625–745 | 128 (1.0) | -38 | 0 | 1 | 416 |
| 775 | 346 | -38 | 0 | 1 | 637 |
| 805 | 761 | -38 | 1 | 0 | 940 (parent 24) |
| 829 | 883 | -38 | 1 | 0 | 1248 (parent 41) |
| 855 | — | — | — | 0 | 65535 |

Over the same interval node 9 keeps rank 256 and ETX 1.0 to the root and lists
35 in `orch_children` at every sample, i.e. it keeps an RX cell on 35's
unicast slot (ts 1, channel offset 9). Hence:

- not parent loss at node 9, not a missing route at node 9 (it still listens),
- not queue exhaustion (q <= 1 at 35),
- not a weak link (RSSI -38 dBm),
- not an OTA cell on node 9's or 35's own Orchestra slots (`orch_hit=0`, no
  schedule change at either node between 740 and 780 s).

The ETX step (1.0 to 2.7 within 30 s, then 5.9) means a burst of unacknowledged
unicast frames on cell (ts 1, ch 9) from 35 to 9.

### Rank cascade (stock RPL behaviour)

With ETX 2.7 the path cost through 9 lifts 35 to rank 637, above the ranks its
own descendants still advertise (24: 609, 41: 621). MRHOF lets 35 pick 24 and
then 41 as parent, forming loops inside the subtree; ranks count up until all
seven nodes reach `INFINITE_RANK` (870–1060 s). Afterwards the subtree
re-attaches only transiently (1–3 samples) and loses TSCH association
repeatedly (15–56 `assoc=0` NET lines per node after 1200 s).

### Why it never recovers

At 3581–3641 s the rest of the network has finished and node 9 is idle. Node
35 selects 9 again, but `knows_us=0`, so its DAO and requests go to the shared
common slot (1 per 31 slots). Node 9's `orch_children` stays empty (the DAO
never gets through), the queue to 9 grows to 5 and the ETX to 9 rises from 2.0
to 7.1 within 60 s; 35 detaches again. The seven stalled nodes keep retrying
OTA requests (about 1050 timeouts each), all through the common slot of the
same neighbourhood, which keeps that slot congested.

### Candidate collider (not proven)

> **Correction (Phase 7):** in sender-based Orchestra the receiver listens on
> its own channel offset, so the 35 -> 9 uplink uses offset `orch_ch(9)` = 11,
> not 9. The candidate below is on another channel and is ruled out; the
> slot-level proof (collider 32 -> 23) is in `phase7-ota-sched-tsch-v6.md`.

Same-cell OTA transmissions exist on (ts 1, ch 9): node 33 sends OTA chunks
to its child 49 (`orch_ch(49) = 9`) in OTA TX cell 1. Node 33 is 52.4 m from
node 9 (inside the 100 m interference range, outside the 50 m transmission
range) and 44.1 m from node 35. Network-wide, child-to-parent links whose
parent has such a same-cell OTA interferer within 100 m reach `max etx > 2.0`
in 57 % of cases (4/7) versus 29 % (12/41) for the other links. However, the
33 -> 49 overlap exists from 381 s while the 35 -> 9 ETX stays exactly 1.0 until
745 s, so this overlap alone does not explain the onset. The colliding frame is
therefore not yet identified.

Root cause of this residual: the v5 OTA schedule avoids a node's own,
parent and children Orchestra slots, but not the (timeslot, channel) cells
that *neighbours* use for Orchestra uplink. Whether the 745 s burst comes from
this cell sharing or from another transmitter needs per-slot evidence.

TSCH link selection (verified in `contiki-ng/os/net/mac/tsch/tsch-schedule.c`,
lines 461–476): of two links in the same ASN, a link with the TX option always
wins over an RX-only link, independent of slotframe handle; only between links
of equal TX option does the lower handle win.

## Conclusion

1. The v2 uplink watchdog is the dominant root cause of the v2–v5 collapse
   (single-variable ablation: 8/49 -> 42/49, 73 % -> 12 % parentless,
   40.0 % -> 8.9 % radio duty). It is now disabled by default.
2. A residual, localized failure remains: one burst of frame loss on a
   single uplink cell (35 -> 9 at ~750 s) triggers a stock RPL rank cascade
   that detaches a seven-node subtree permanently. The verified nodes
   finish with median 1409 s, against 3028 s in the baseline.

## Recommended next step

Per-slot TSCH evidence for nodes 9, 33 and 35 over 700–800 s (TX/RX outcome
per ASN on ts 1, channel offset 9), e.g. via a DIAG-gated TSCH TX callback that
logs the slotframe, timeslot, channel offset and MAC status of every unicast
frame to the preferred parent. If the collider is a neighbour's OTA TX cell,
extend `compute_cfg()` to exclude OTA TX cells whose (ts, ch) equals the
Orchestra uplink cell of any known neighbour.
