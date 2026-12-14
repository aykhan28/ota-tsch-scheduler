# Phase 2: 50-node / 180 KB benchmark and scheduler v2

Scenario: `ota-sim/ota-sim.csc` (1 BR + 49 nodes, 180 KB image, seed 1,
lossless UDGM, global OTA timeout 21600 s after the update start). All runs
use the same Contiki-NG revision; the Orchestra baseline was re-run with the
current tree (`OTA_SCHED_TSCH=0`) and reproduces `ota-sim/logs-180kb/`
exactly (5585.6 s, 49/49, 5.03 % / 22.36 %), so the Phase 1 side changes
(`TSCH_SCHEDULE_CONF_MAX_LINKS`, watchdog wildcard) do not alter it.

## Variants

| Name | Description |
|---|---|
| baseline | Orchestra only (EB 397, sender-based unicast 17, common 31) |
| v1 | Dedicated OTA slotframe (len 7, 2 dedicated TX cells per parent, level-staggered) |
| v2a | v1 + parent-loss/desync guard + early RX shutdown |
| v2 | v2a + shared (CSMA backoff) OTA TX cells + uplink watchdog (final code) |
| v2-L7K2 / L11K2 / L13K1 | v2a + shared TX with slotframe length/cells varied (no uplink watchdog), stopped early |

## Results

| Metric | baseline | v1 | v2a | v2 |
|---|---|---|---|---|
| Verified nodes | **49/49** | 33/49 | 35/49 | 36/49 |
| BR ALL DONE after update start | **5585.6 s** | 21600 s (timeout) | 21600 s (timeout) | 21600 s (timeout) |
| Per-node OTA time min / median / max (verified nodes) | 523 / 3028 / 5346 s | 175 / **817** / 17204 s | 177 / 818 / 22398 s | 175 / 855 / 13206 s |
| Request timeouts | 15316 | 9713 | 19805 | 20598 |
| NOTREADY | 5513 | 2116 | 2253 | 2186 |
| Duty cycle avg / max (during the node's update window) | **5.03 % / 22.36 %** | 11.91 % / 19.16 % | 8.10 % / 49.81 % | 9.41 % / 29.24 % |
| Radio-on per node avg / max (nodes that logged ENERGY) | 268 / 1246 s | 2590 / 4435 s | 1783 / 11157 s | 2099 / 6916 s |
| Radio-on, 22 nodes finished in all runs (avg) | 219 s | 2600 s | 1112 s | 1534 s |
| Relay 33 (baseline: busiest, 12184 chunks sent) | OK, 2857 s | never got the image | never got the image | never got the image |
| Relay 36 / 21 OTA time | 3034 / 3406 s | 805 / 810 s | 805 / 810 s | 803 / 805 s |

Stopped variants (no uplink watchdog; partial at the sim time shown):
L7K2 28/49 at 9349 s, L11K2 30/49 at 11105 s, L13K1 32/49 at 11286 s.

Important caveat for the energy rows: in every scheduler run the update
window is the 21600 s global timeout (nodes stay in update mode, and in
TSCH, until END), while the baseline update lasts 5586 s. Absolute radio-on
time is therefore dominated by the 3.9x longer window and by stuck nodes
scanning after TSCH desynchronisation; it is not a per-transfer cost.

## Findings

1. **The data plane works where the tree is stable.** Upper/mid-tree nodes
   finish 3.5-3.7x faster than with Orchestra (matched median
   2837 s -> 817 s; relays 36 and 21 finish in ~805 s instead of
   3034/3406 s).
2. **A deep subtree collapses.** The unfinished nodes are not scattered: they
   are the subtree behind relays 33 and 42 (branch 45 -> 36 -> 34 -> BR)
   plus the 21/43 edge. Parent loss (`rank=65535`) affects ~30 % of STATUS
   lines from the first minutes after the update starts, versus 1-2 % in the
   baseline; the onset coincides with the start of OTA traffic.
3. **Air time is not the root cause.** Halving the OTA duty (length 11) or
   cutting it by ~4x (length 13, 1 cell) did not change the outcome
   (28-32/49 stuck in the same subtree), and the TSCH desync scan periods are
   only ~2.4x the baseline (6 % of Energest periods).
4. **Orchestra sender-based deadlock.** Stuck children keep pointing to
   parents that report `children=0`. A child transmits to its parent in its
   own Orchestra cell once a DAO has been MAC-ACKed
   (`orchestra_parent_knows_us = 1`, `orchestra.c:79-88`), but the parent
   listens there only while it holds a route via the child. Once a DAO
   refresh is lost the route expires and the child talks to a deaf parent.
   The v2 uplink watchdog (clear `orchestra_parent_knows_us`, send a DAO via
   the common slot) fires as intended, but it raised completion only from
   35 to 36 nodes: it helps, and it is not sufficient on its own.
5. **Rank/level churn at high-fanout relays (open lead).** Relay 33
   (5 children) starts oscillating its RPL level within 30 s of the update
   start (5 -> 7 -> 6 -> 7 -> 8 -> 10 -> 9 -> 11), switches parent twice
   and becomes parentless at 486 s, before it receives any page. Every level
   change triggers the v1 DIO-timer reset, so the scheduler may be
   amplifying ETX-driven rank churn into DIO bursts in the shared common
   slot. This is the main hypothesis for v3.
6. **Slotframe alignment with Orchestra is harmful** (test-small: 9131 s
   versus 88 s). With an aligned slotframe every conflict is permanent; a
   child's Orchestra RX cell for one of its own children (handle 2) always
   wins over the parent's OTA cell (handle 10), and a parent cannot know its
   grandchildren. Coprime lengths rotate such conflicts. Alignment is kept as
   an experimental option (`OTA_SCHED_CONF_ALIGN_ORCHESTRA`, default 0).
7. **Early RX shutdown is effective.** v1 -> v2a cut the mean duty cycle
   from 11.91 % to 8.10 %, and the mean radio-on time of the 22 nodes that
   finished in all runs from 2600 s to 1112 s, with no loss of speed.
8. **Shared TX cells are neutral on test-small** (88.0 s vs 76.6 s with
   dedicated cells, 0 timeouts) and remove the risk of permanent collisions
   between same-level parents with equal channel offsets.

## v2 code summary (`ota-sim/ota-sched-tsch.c`)

- Parent-loss / desync guard: no OTA cells while `!tsch_is_associated`, no
  DAG, or infinite rank; a TSCH time-source change triggers an immediate
  re-evaluation through the Orchestra `new_time_source` callback (process
  context: `tsch_reset()` / association, never the slot-operation ISR).
- Early RX shutdown: RX cells removed once `ota_pages_complete() >= num_pages`;
  TX cells kept to serve children.
- Shared OTA TX cells (`OTA_SCHED_CONF_SHARED_TX`, default 1).
- Uplink watchdog (`OTA_SCHED_CONF_UPLINK_STALL_TIMEOUTS`, default 3 timeouts
  without page progress; at most one recovery per 30 s).
- Optional Orchestra alignment (`OTA_SCHED_CONF_ALIGN_ORCHESTRA`, default 0).

## Next steps (v3 candidates)

1. Stop amplifying rank churn: remove or rate-limit the DIO reset on level
   change, and freeze the TX level for the duration of a page burst (or use a
   hysteresis band on `DAG_RANK`).
2. Protect the RPL uplink during updates: increase MRHOF hysteresis
   (`RPL_CONF_PARENT_SWITCH_THRESHOLD`, README recommendation) and shorten
   the EB period (README recommendation 8) so desynchronised nodes re-join
   quickly.
3. Throttle NOTREADY traffic from relays without pages (relay 33 had five
   children polling it before it held a single page).
4. Validate with a second seed and a lossy radio model before tuning further.
