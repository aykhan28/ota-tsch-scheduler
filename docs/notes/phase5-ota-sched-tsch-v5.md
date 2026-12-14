# Phase 5: Orchestra-aligned zero-preemption OTA slotframe (v5) — negative result

Hypothesis (from Phase 4): OTA TX cells preempt Orchestra RX cells, because
TSCH always prefers a link with the TX option over an RX-only link regardless
of the slotframe handle (`tsch_schedule_get_next_active_link()`); aligning the
OTA slotframe with the Orchestra unicast slotframe and never placing OTA cells
on Orchestra unicast slots should stop the DODAG collapse.

Result: preemption of Orchestra unicast cells is eliminated by construction
(verified in every schedule installation), `test-small.csc` passes, but the
50-node benchmark still collapses (8/49 verified, ~73 % parentless). Unicast
cell preemption is therefore **not** the root cause of the 50-node collapse.

## Orchestra facts (verified)

`logs/phase5_orchestra_formula.json` (agy, read-only) and the source:

- `get_node_timeslot(a) = ORCHESTRA_LINKADDR_HASH(a) % ORCHESTRA_UNICAST_PERIOD`,
  `get_node_channel_offset(a) = HASH(a) % (MAX - MIN + 1) + MIN` with
  `HASH(a) = a->u8[LINKADDR_SIZE - 1]`, MIN 2, MAX 15
  (`orchestra-rule-unicast-per-neighbor-rpl-storing.c:68-86`, `orchestra-conf.h:101,142,149`).
- Rule handles with the OTA rule in `ORCHESTRA_CONF_RULES`: EB 0, OTA rule 1
  (creates no slotframe), unicast 2, common 3.
- **Correction:** agy concluded "receiver-based" from `project-conf.h`
  alone. `ota-sim/Makefile:25-26` sets
  `ORCHESTRA_CONF_UNICAST_SENDER_BASED=1` (baseline included). In
  sender-based mode a node transmits in its own slot and listens in the slots
  of its parent and children, all links on its own channel offset (lines
  114-127, 239-246); a packet's channel offset is the receiver's
  (line 209). A compile-time `#error` in `ota-sched-tsch.c` now guards this
  assumption.

## v5 design (`ota-sched-tsch.c`)

| Item | v5 |
|---|---|
| OTA slotframe | handle 10, length `ORCHESTRA_UNICAST_PERIOD` (17): same ASN-to-timeslot mapping as the Orchestra unicast slotframe |
| Orchestra slots | own slot (TX), parent's and known children's slots (RX) |
| Forbidden for OTA TX | Orchestra slots + own OTA RX cells |
| Forbidden for OTA RX | Orchestra slots |
| Candidates | `cand(id, j) = (3 id + 7 j) % 17`, window `j < 6` |
| Parent TX | first free candidates of its own window; 2 cells whenever it has a child (see below) |
| Child RX | parent's window minus its own Orchestra slots |
| Channel | the receiving child's Orchestra channel offset, set per packet via the link selector (`PACKETBUF_ATTR_TSCH_CHANNEL_OFFSET`); child RX cells use the same offset |
| Rank | not used |
| Kept | early RX shutdown, parent-loss guard, uplink watchdog, slotframe removal at END |
| Trace | `schedule: own_ts=.. rx_ch=.. orch=<mask> orch_hit=<n>`; `orch_hit` = OTA cells on Orchestra slots, must be 0 |

Deviations from the Phase 5 request, with reasons:

1. **Sender-based roles.** The forbidden set (own, parent, children slots)
   is the requested one; in sender-based Orchestra the own slot is the TX
   cell and the others are RX cells.
2. **Receiver channel instead of `2 + (parent_id + 5 j) % 14`.** A first
   draft used per-parent channels. A child does not listen on the parent's
   OTA channel in the slots of its own children (its Orchestra RX cell wins
   there), which the parent cannot know. Transmissions in those slots failed,
   the shared-cell backoff and TSCH's head-of-line queue rule
   (`tsch_queue_get_packet_for_nbr()` only checks the head packet) stalled
   the children, OTA requests timed out network-wide at the same time, the
   watchdog fired on almost every node together, and an RPL loop formed
   (node 4 selected its child 2 as parent). Draft on `test-small.csc`:
   9/9 but 4037.8 s, 4224 timeouts, 57 % parentless, 30 % duty cycle.
   With the receiver's channel, the child hears its parent in every window
   slot (in its children's slots through its Orchestra RX cell, same offset).
3. **K = 2 also for single-child parents.** The parent cannot know its
   grandchildren's slots; with a single TX cell on such a slot one child
   could not be served at all.

## Results

### test-small.csc (1 BR + 9 nodes, 16 KB)

| Build | Verified | BR ALL DONE | Timeouts | Parentless | Duty cycle avg / max |
|---|---|---|---|---|---|
| v2 | 9/9 | 88.0 s | 0 | — | — |
| v4 | 9/9 | 135.3 s | 0 | 0 % | 7.63 / 10.57 % |
| v5 draft (per-parent channel) | 9/9 | 4037.8 s | 4224 | 57 % | 30.04 / 84.31 % |
| **v5** | **9/9** | 148.7 s | **0** | 0 % | 10.50 / 14.20 % |

v5: `orch_hit=0` in all installations, 0 watchdog recoveries.

### ota-sim.csc (50 nodes, 180 KB, seed 1), bounded to 7200 s

The simulation timeout was temporarily set to 7200 s and restored to
25200 s afterwards. All metrics use t <= 7200 s for every run. Radio duty is
the mean Energest Rx+Tx share of the 49 non-root nodes over 300–7200 s
(baseline includes its idle time after 5886 s).

| Metric | Baseline | v2 | v3 | v4 | **v5** |
|---|---|---|---|---|---|
| Verified at t <= 7200 s | **49/49** | 24/49 | 26/49 | 9/49 | **8/49** |
| BR ALL DONE | **5585.6 s** | — (36/49 at 21600 s) | — (26/49 at 21600 s) | — | — |
| Median per-node OTA time (verified nodes) | 3028 s | 855 s | 719 s | 1893 s | 1321 s |
| Parentless STATUS lines, 1800–2400 s | 9 % | 40 % | 40 % | 69 % | 73 % |
| Radio duty 300–7200 s (Rx / Tx) | 6.35 % (6.02 / 0.32) | 16.99 % | 20.51 % | 35.95 % | 40.03 % (39.86 / 0.17) |
| Uplink-watchdog recoveries | — | 964 | 793 | 1415 | 1133 |
| OTA cells on Orchestra unicast slots | — | yes | yes | yes | **0** |

v5 time series (non-root STATUS lines, 600 s buckets):

| t [s] | 0 | 600 | 1200 | 1800–7200 |
|---|---|---|---|---|
| parentless | 5 % | 41 % | 62 % | 70–75 % |
| mean pages (of 180) | 13 | 43 | 71 | 77 (stalled) |

The high radio duty of v2–v5 comes from parentless nodes, not from OTA cells
(Tx share stays below baseline).

## What was ruled out

| Candidate | Evidence |
|---|---|
| RPL/TSCH parameter tuning | v4/v5 use the stock configuration |
| Rank-dependent cells | v4/v5 use node-ID cells |
| OTA cells preempting Orchestra unicast cells | v5 `orch_hit=0`, still collapses |
| Queue-buffer exhaustion | mean `qfree` 11.6–13.4 in v5, as in baseline |
| OTA alternate-source fallback through the common slot | baseline has more fallbacks (626 vs 510 by 1200 s) |
| Grandparent OTA colliding with grandchild uplink at the parent (same slot, same channel in v5) | only 2–4 of ~40 (G, P, c) chains affected at 400–500 s; the first failing node is not among them |

## Open lead

The uplink watchdog (added in v2, absent from the baseline) fires 790–1420
times per run. Each firing clears `orchestra_parent_knows_us`, which moves
all unicast of that node to its parent onto the shared common slot (1 per
31 slots, also carrying every neighbour's DIOs and DAOs), and sends a DAO.
In v5, 13 nodes fired it before the first rank inflation (481 s); the first
failing node (35) fired at 438, 468 and 498 s. In the v5 draft small run,
simultaneous firings on most nodes immediately preceded the collapse. Whether
the watchdog causes the collapse or only reacts to it is not established.

## Recommended next step

One controlled 7200 s run of v5 with the uplink watchdog disabled (single
factor). If the collapse disappears, the watchdog is the common cause of
v2–v5; if not, instrument the TSCH layer (per-slot TX/RX outcome for the
first failing nodes, `TSCH_LOG_CONF_PER_SLOT`) around 400–500 s.
