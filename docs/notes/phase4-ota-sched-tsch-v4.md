# Phase 4: rank-independent parent-ID OTA slotframe (v4) — negative result

Hypothesis: v1–v3 lost RPL parents because (a) RPL/TSCH control-plane
parameters were modified and (b) OTA cells were tied to the volatile RPL
rank/level, so parents and children desynchronised on rank changes. v4
removes both factors. The hypothesis is **refuted**: with stock RPL/TSCH
settings and rank-independent cells, the network still collapses (~70 %
parentless), and v4 completes fewer nodes than v2.

## Configuration (`project-conf.h`, `Makefile`)

Restored to the v2 state, which differs from the Orchestra baseline only by
the OTA Orchestra rule hook and `TSCH_SCHEDULE_CONF_MAX_LINKS 48`. Removed
from v3: project MRHOF copy (`ota-rpl-mrhof.c`, switch threshold 192),
`RPL_CONF_DEFAULT_LIFETIME 60`, `TSCH_CONF_MAX_KEEPALIVE_TIMEOUT 20 s`,
`TSCH_CONF_DESYNC_THRESHOLD`, runtime EB-period changes. DAO-ACK stays at
the default (off).

## v4 scheduler (`ota-sched-tsch.c`)

| Item | v4 |
|---|---|
| OTA slotframe | handle 10, length 11 (prime, coprime to Orchestra 397 / 17 / 31) |
| Node ID | 16-bit Cooja mote ID from the last two link-address bytes |
| Primary cell | `ts0 = (3 id) % 11`, `ch0 = 2 + id % 14` |
| Secondary cell | `ts1 = (3 id + 5) % 11`, `ch1 = 2 + (id + 7) % 14` |
| Parent TX | primary if >= 1 child, plus secondary if >= 2 children (shared TX cells) |
| Child RX | both cells of the preferred parent (the child cannot know the parent's child count; idle listening costs only the guard time) |
| Conflicts | own TX cell on a parent RX timeslot: RX wins, the other own cell is used; if both collide (own ID == parent ID mod 11), the parent's secondary RX cell is dropped for own TX |
| Rank / level | not used: no level computation, latching, dual-level cells or `rpl_reset_dio_timer()` |
| Kept from v2 | early RX shutdown, parent-loss guard (no association / DAG / preferred parent -> empty slotframe), uplink watchdog, slotframe removal at END |

## Results

### test-small.csc (1 BR + 9 nodes, 16 KB)

| Build | Verified | BR ALL DONE | Per-node min / median / max | Timeouts |
|---|---|---|---|---|
| v2 | 9/9 | 88.0 s | — | 0 |
| v3 final | 9/9 | 104.4 s | — / 49.4 / 60.9 s | 0 |
| **v4** | **9/9** | 135.3 s | 33.4 / 60.9 / 70.8 s | 0 |

22 schedule installations in total; the conflict fallback (`tx_cells=0x2`)
was exercised once.

### ota-sim.csc (50 nodes, 180 KB, seed 1), bounded to 7200 s

The simulation timeout was temporarily reduced from 25200 s to 7200 s
(longer than the baseline's 5585.6 s completion) and restored afterwards.
For a fair comparison, the other runs are also evaluated at t <= 7200 s.

| Metric | Baseline | v2 | v3 | **v4** |
|---|---|---|---|---|
| Verified at t <= 7200 s | **49/49** | 24/49 | 26/49 | **9/49** |
| Verified at end of run | 49/49 (5585.6 s) | 36/49 (21600 s) | 26/49 (21600 s) | 9/49 (7200 s) |
| Parentless STATUS lines, 1800–2400 s | 9 % | 40 % | 40 % | 69 % |
| Uplink-watchdog recoveries (t <= 7200 s) | 0 (not built) | 964 | 793 | 1415 |
| OTA schedule installations (t <= 7200 s) | — | 1708 | 1284 | 1902 |
| Max finite rank | 2916 | | | 3685 |

v4 time series (600 s buckets of STATUS lines, non-root nodes):

| t [s] | 0 | 600 | 1200 | 1800 | 2400–7200 |
|---|---|---|---|---|---|
| parentless | 5 % | 43 % | 61 % | 69 % | 68–72 % |
| mean pages (of 180) | 12 | 38 | 58 | 69 | 71 (stalled) |

The first nodes lose their parent at 508–630 s, i.e. 200–330 s after the
update starts at 300 s. Before losing the parent, ranks inflate (e.g. 1322,
1546, 2577), which is consistent with ETX degradation on the uplink rather
than with a rank-dependent schedule mismatch. Progress stops at ~2400 s and
the 9 verified nodes are 4, 9, 18, 21, 27, 29, 34, 36 and 45.

## Findings

1. **Rank coupling and RPL tuning are not the root cause.** v4 has neither
   and collapses harder than v2/v3. Schedule installations did not drop
   (1902), because parent switches and child-set changes still occur.
2. **Leading hypothesis: OTA TX preempts Orchestra RX.** In
   `tsch_schedule_get_next_active_link()` (`tsch-schedule.c`), when links of
   different slotframes overlap, a link with the TX option always wins over
   an RX-only link; the slotframe handle only breaks ties between links with
   the same TX flag. Handle 10 therefore does not give the OTA slotframe
   lower priority against Orchestra RX cells. A parent's OTA TX cell almost
   always has a queued chunk (the root alone sent 13352 OTA frames by
   1800 s), so it overrides the parent's Orchestra RX cells (its children's
   sender-based unicast cells and its time source's EB cell) whenever they
   coincide. Children's DAOs, keep-alives and OTA requests are then lost,
   their uplink ETX rises, ranks inflate and nodes drop out of the DODAG.
   This affects v1–v4 alike; it is not yet verified by a controlled run.
3. Why v4 is worse than v2 is not isolated. Candidates: v4 gives every
   node with >= 2 children two TX cells regardless of depth, so more parents
   preempt their Orchestra RX cells at the same time; and with ID-based
   cells, neighbouring parents no longer share a level-ordered pattern.

## Recommended next step

Make the OTA slotframe unable to preempt Orchestra RX:

- Align the OTA slotframe with the Orchestra unicast slotframe (length 17
  or a multiple) and never place an OTA TX cell on the timeslot of the own,
  the parent's or any child's Orchestra unicast cell (the v2
  `OTA_SCHED_ALIGN_ORCHESTRA` idea, applied together with the stock
  configuration), or
- send OTA chunks only in the parent's own Orchestra TX cell plus extra
  cells known to be free, instead of an independent coprime slotframe.

Validate with one controlled 7200 s run before combining it with any other
change.
