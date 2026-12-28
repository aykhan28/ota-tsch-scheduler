# OTA-aware TSCH scheduler: final benchmark report

## 1. Problem

A border router (BR) distributes a 180 KB firmware image over a
6TiSCH network. The network runs Contiki-NG with TSCH, Orchestra in
sender-based storing mode, and RPL classic. The image travels page by page
down the RPL tree as a pipeline:
- each child requests pages from its preferred parent (`REQ`);
- the parent answers with chunks (`DATA`) or with `NOTREADY` while it does
  not yet hold the page itself.

The benchmark is `ota-sim/ota-sim.csc`: 1 BR + 49 nodes in Cooja, with UDGM
(50 m TX range, 100 m interference range) and a lossless medium.

The stock Orchestra schedule completes the update but is slow. Each node
gets one shared unicast TX cell per 17-slot period, which carries the OTA
traffic together with RPL and keep-alives.

The goal was a scheduler that adds dedicated OTA capacity during the update
only. It switches in on `ANNOUNCE(UPDATE)` and switches out on `ANNOUNCE(END)`
through the `ota-sched.h` hooks. It must:
- verify the image on **every** node (49/49);
- finish faster than the baseline;
- not destabilise RPL.

## 2. Root causes found

The OTA-aware variants v1–v5 completed far fewer nodes than the baseline and
collapsed the DODAG: 40–73 % of the nodes had no RPL parent at
1800–2400 s. Four causes were isolated, each by a single-variable experiment
or by a passive radio-medium trace.

1. **Uplink watchdog deadlock (Phase 6).**
   - The v2–v5 "uplink watchdog" cleared `orchestra_parent_knows_us` when a
     child's requests stalled. Every child-to-parent unicast (DAO,
     keep-alive, REQ) then went to the shared common cell (1 slot in 31).
   - That cell starves under load, so the next stall fired the watchdog
     again: it fired 1133 times in v5, including on the first node to fail
     before any rank inflation.
   - Disabling only the watchdog took v5 from 8/49 to 42/49.
2. **2-hop hidden-terminal interference (Phase 7).**
   - OTA cells reused Orchestra unicast channel offsets (2..15).
   - In sender-based Orchestra a node receives on its **own** channel offset
     at its children's timeslots. OTA bursts of a node 50–100 m away, out of
     decoding range but inside interference range, on the same (timeslot,
     offset) destroyed those uplinks.
   - The radio-medium trace attributed 37/37 unacknowledged 35→9 frames to
     same-channel OTA transmissions of 32→23. None of the 25 acknowledged
     frames overlapped such a transmission.
   - Moving OTA cells to offsets 0/1, which Orchestra unicast never uses,
     cut parentless time to 2.4 %.
3. **Common-cell starvation by fallback OTA requests (Phase 9).**
   - The OTA client (`pick_source()`) switches to a non-parent neighbour
     after 6 `NOTREADY` replies or timeouts. In a pipelined tree
     `NOTREADY` replies are normal, so this happens all the time.
   - The schedule has no cell towards a non-parent neighbour, so the
     requests and their replies all go through the common cell. That cell
     is also the only path for DIOs and initial DAOs and keep-alives.
   - In v7 (300–650 s, nodes 41/44/5), 85.9 % of the lost uplink frames
     collided with OTA frames on the common cell, and 92 % of the OTA
     requests there went to non-parent neighbours.
4. **OTA TX cells preempting Orchestra RX cells (Phase 5).**
   - TSCH prefers a TX link over an RX-only link regardless of slotframe
     priority. This was removed by construction (Orchestra-aligned
     17-slot OTA slotframe with a busy-slot mask).
   - It was necessary but not sufficient: v5 still collapsed until causes 1–3
     were removed.

Ruled out along the way:
- rank/level-dependent cell placement (v4, Phase 4);
- RPL/TSCH parameter changes (v3, Phase 3);
- TSCH desynchronisation, slot overrun and bursts (Phase 7).

## 3. Final scheduler architecture (`ota-sim/ota-sched-tsch.c`, v8)

The scheduler is an extra Orchestra rule (`ota_sched_orchestra_rule`,
inserted after the EB rule in `project-conf.h`) plus the three hooks from
`ota-sched.h`.

- **`ota_sched_update_begin()`** adds the OTA slotframe:
  - handle 10;
  - length 17, equal to and aligned with the Orchestra unicast period;
  - a refresh every 2 s.
- **Cell placement** (`compute_cfg()`):
  - Each node has a candidate sequence `cand(id, j) = (7·id + 5·j) mod 17`.
    The stride 5 is coprime to 17, so the sequence is a permutation.
  - A parent takes up to 2 TX cells from the first 6 candidates of its own
    sequence, skipping the slots listed below.
  - A child listens on its parent's 6 candidates (RX window). Child and
    parent compute the same cells from IDs alone, with no signalling.
  - Ids are spread so that neighbouring parents rarely share a timeslot.
- **Zero RX preemption:**
  - The node's own, its parent's and its children's Orchestra unicast
    timeslots are never used.
  - A per-child busy mask (`update_child_busy()`) also excludes the child's
    own Orchestra slot and those of the child's descendants (from the
    routing table). An OTA frame for a child is therefore never sent when
    that child must listen on Orchestra.
  - The `orch_hit=0` check is logged at every installation.
- **Orthogonal OTA channels:**
  - OTA cells use channel offset `parent_id & 1` ∈ {0, 1}. Orchestra unicast
    uses only 2..15, so OTA traffic never shares a channel with an Orchestra
    uplink of any node, including 2-hop neighbours.
  - A compile-time check enforces the default Orchestra offset layout.
- **`ota_sched_alt_source_allowed()`** returns 0 while the OTA schedule is
  installed. The OTA client then requests pages only from its RPL preferred
  parent, which keeps OTA traffic off the common cell.
  - The weak default in `ota-sched-default.c` returns 1, so the baseline
    client is unchanged.
  - `-DOTA_SCHED_CONF_ALT_SOURCE=1` restores the fallback.
- **Packet steering** (`rule_select_packet()`):
  - Link-local OTA UDP frames to a child (`DATA`, `NOTREADY`) are bound to
    the OTA slotframe, restricted to the cells allowed by that child's busy
    mask.
  - Upstream `REQ`, the routed `DONE`/`DONE_ACK`, RPL and keep-alives stay
    on Orchestra.
- **Early RX shutdown:** once the local image is verified, the RX window is
  removed, but TX cells for unfinished children stay.
- **Parent-loss guard:** without TSCH association, a DAG or a preferred
  parent, the OTA slotframe is emptied.
- **`ota_sched_update_end()`** removes the OTA slotframe.
  `tsch-stale-watchdog.c` drops packets still bound to removed links. The
  stock Orchestra schedule is then fully restored.
- **Defaults:**
  - `OTA_ENABLE_UPLINK_WATCHDOG=0`;
  - `OTA_SCHED_CONF_DIAG=0`;
  - `project-conf.h` RPL/TSCH settings identical to the baseline.

## 4. Evolution (seed 1, 50 nodes, 180 KB)

The OTA runs from v2 on were evaluated at t ≤ 7200 s unless they completed
earlier. Radio-on and duty are Energest Rx+Tx of the 49 non-root nodes from
the update start (300 s) to the end of the run. Runs that completed stop
shortly after ALL DONE.

| Build | Key change | Verified | BR ALL DONE | Per-node median / max | Parentless 1800–2400 s | Duty | Radio-on |
|---|---|---|---|---|---|---|---|
| Orchestra baseline | stock schedule | **49/49** | 5585.6 s | 3028 / 5346 s | 9.3 % | 6.35 % | 17,540 s |
| v1 | first OTA slotframe | 33/49 (21600 s) | — | 817 / 17204 s | — | — | — |
| v2 | tuned cells + uplink watchdog | 24/49 (36/49 at 21600 s) | — | 845 / 6533 s | 40.5 % | 16.99 % | 57,449 s |
| v3 | RPL/TSCH stability tweaks | 26/49 | — | 719 / 2695 s | 40 % | 20.51 % | — |
| v4 | rank-independent parent-ID cells | 9/49 | — | 1893 s / — | 69 % | 35.95 % | — |
| v5 | Orchestra-aligned, zero RX preemption | 8/49 | — | 1321 s / — | 73.5 % | 40.03 % | 135,356 s |
| v5, watchdog off | single-variable ablation | 42/49 | — | 1409 / 2063 s | 12.1 % | 8.87 % | 29,983 s |
| v6 | OTA on offset 0 + child busy mask | 41/49 | — | 2632 / 6777 s | 2.4 % | 10.11 % | 34,172 s |
| v7 | dual offset {0,1}, spread cells | 45/49 | — | 2878 / 6661 s | 11.3 % | 10.37 % | 35,071 s |
| **v8** | **no non-parent OTA source** | **49/49** | **2786.9 s** | **2439 / 2739 s** | **0.0 %** | 12.91 % | **17,841 s** |
| v9 (rejected) | v8 + 3 TX cells, offset 0 only | 49/49 | 4331.4 s | 4054 / 4298 s | 0.0 % | 13.22 % | 28,369 s |

The v1 figures are at the end of the run. v3, v4 and v5 list only the
metrics recorded in their phase notes.

**v9 (Phase 10).** It kept every v8 invariant and changed only two
compile-time settings: `-DOTA_SCHED_CONF_MAX_TX=3 -DOTA_SCHED_CONF_CH=0`.
It regressed on every metric:
- ALL DONE 55 % later;
- radio-on +59 %;
- 2.2x more `NOTREADY` replies and 2x more request timeouts.

With a single OTA offset, every active parent within interference range
shares one channel, and a third TX cell per parent adds to the contention.
v8 (2 TX cells, offsets {0,1}) stays the production setting. v9 needs no
code, only those two flags.

## 5. Multi-seed validation (seeds 1–5)

Setup:
- Scenario `ota-sim.csc` with `<randomseed>` set to 1..5. The seed changes
  only the radio/MAC randomness. Node positions are fixed in the `.csc`, so
  all five seeds use the same topology.
- Baseline is `OTA_SCHED_TSCH=0`; OTA-TSCH is the final v8 scheduler.
- Each run was capped at 14400 s and stops by itself at ALL DONE.
- Each run was built and run from its own copy of `ota-sim/`; the tracked
  `.csc` was not modified. The copy method reproduces the Phase 9 seed-1 v8
  result exactly (2786.9 s).
- The aggregate was produced by `scripts/summarize_multiseed.py`.

Per run:

| Seed | Baseline verified | Baseline ALL DONE | Baseline radio-on | OTA-TSCH verified | OTA-TSCH ALL DONE | OTA-TSCH radio-on | Speedup |
|---|---|---|---|---|---|---|---|
| 1 | 49/49 | 5585.6 s | 17,540 s | 49/49 | 2786.9 s | 17,841 s | 2.00x |
| 2 | 49/49 | 8684.7 s | 24,864 s | 49/49 | 4315.6 s | 22,612 s | 2.01x |
| 3 | 49/49 | 8747.4 s | 27,709 s | 49/49 | 3518.3 s | 18,830 s | 2.49x |
| 4 | **39/49** (not done at 14400 s) | — | 87,902 s* | 49/49 | 3149.7 s | 21,667 s | ≥ 4.48x |
| 5 | **13/49** (not done at 14400 s) | — | 263,789 s* | 49/49 | 7943.2 s | 34,480 s | ≥ 1.78x |

\* Accumulated until the 14400 s cap without completing. The figure is
not comparable to a completed update.

In baseline seed 5 the DODAG collapses after ~1200 s: 64–69 % of the nodes
are parentless and progress stops at about page 59 of 180. In seed 4,
20–27 % of the nodes are parentless and progress stops at about page 151.
For seeds 4 and 5, the speedup is a lower bound. ALL DONE is measured from
the update start at the BR (~301 s), so the baseline's bound is the time
from the update start to the 14400 s cap (~14100 s).

Aggregate over the five seeds (mean ± std [min, max]):

| Metric | Orchestra baseline | Final OTA-TSCH (v8) |
|---|---|---|
| Runs with all nodes verified | 3/5 | **5/5** |
| Verified nodes | 39.8 ± 15.6 [13, 49] | **49 ± 0 [49, 49]** |
| BR ALL DONE (completed runs only) | 7672.6 ± 1807.6 s [5585.6, 8747.4] (n=3) | 4342.7 ± 2090.9 s [2786.9, 7943.2] (n=5) |
| Speedup, paired seeds 1–3 | — | **2.17x ± 0.28 [2.00, 2.49]** |
| Per-node OTA median (verified nodes) | 2460 ± 759 s [1333, 3028] | 2079 ± 659 s [1419, 2971] |
| Per-node OTA max (verified nodes) | 6544 ± 2725 s [2286, 8661] | 4296 ± 2091 s [2739, 7889] |
| Total radio-on, completed seeds 1–3 | 23,371 ± 5,246 s | **19,761 ± 2,518 s** |
| Total radio-on, all seeds (incl. capped runs) | 84,361 ± 104,189 s | 23,086 ± 6,665 s |
| Radio duty (300 s to end of run) | 13.89 ± 13.87 % [5.79, 38.18] | 11.32 ± 1.95 % [8.82, 13.65] |
| Parentless 1800–2400 s | 22.1 ± 24.1 % [7.3, 64.5] | 10.7 ± 9.9 % [0.0, 24.9] |
| Request timeouts | 10,470 ± 5,622 | 2,080 ± 973 |
| NOTREADY replies | 3,607 ± 2,197 | 9,063 ± 4,956 |

Reading the table:
- **Completion.** v8 verified the image on every node in all five seeds.
  The stock schedule did so in three.
- **Speed.** On the three seeds that both complete, v8 is 2.0–2.5x faster.
  - The two clients do not follow the same rule. The baseline's OTA client
    falls back to other IPv6 neighbours as a source when its parent makes no
    progress (`ota_sched_alt_source_allowed()` returns 1). v8's client
    requests only from its RPL preferred parent while the OTA schedule is
    installed. The speedup therefore measures the scheduler together with
    this client difference, not the scheduler alone.
  - Its per-node maximum is lower in four of the five seeds. In seed 5 it is
    higher (7889 s against 2286 s), and the baseline's figure covers only
    the 13 nodes that verified the image.
- **Energy.**
  - On the three completed seeds, the network's total radio-on time is lower
    with v8 (-15 % on average). Seed 1 is the exception: +1.7 %.
  - The duty cycle is higher with v8, but over a much shorter update.
  - On the two seeds where the baseline does not complete, its radio-on time
    is 4–8x higher than v8's.
- **Stability.**
  - v8 is not free of parent loss. Parentless time in 1800–2400 s ranges
    from 0 % (seed 1) to 24.9 % (seed 5), mostly early in the update. In
    seed 5, 17–31 % of the nodes were parentless between 0 and 1800 s and
    7–9 % after 4800 s, and the run still completed.
  - v8's parentless time is still lower than the baseline's in every seed:
    in seed 4 it is 16.0 % against 18.4 %, and in seed 5 it is 24.9 %
    against 64.5 %.
  - Seed 5 is the hard seed for both. v8 needs 7943 s there, where the
    baseline stalls at 13/49.
- **Traffic.**
  - v8 has 5x fewer request timeouts.
  - It has more `NOTREADY` replies, which is the expected cost of waiting on
    the parent instead of switching source. They are sent on the OTA plane.

Limitations:
- One scenario: 50 nodes, 180 KB, a lossless UDGM medium, and one Contiki-NG
  revision.
- Five seeds.
- The cause of the early parent loss in v8 seeds 4 and 5 has not been traced
  at slot level.

## 6. Reproduction

```bash
make -C ota-sim TARGET=cooja                    # OTA-TSCH scheduler (default, OTA_SCHED_TSCH=1)
make -C ota-sim TARGET=cooja OTA_SCHED_TSCH=0   # stock Orchestra baseline
```

The Cooja scenario `ota-sim/ota-sim.csc` builds the firmware through its
`<commands>` make line. To run a seed or a variant without touching the
tracked files, copy `ota-sim/` to a scratch directory:
- edit `<randomseed>` in the copy's `.csc`;
- append `CONTIKI=<abs path>/contiki-ng OTA_SCHED_TSCH=0|1` to both make lines;
- put extra `-D` flags into the copy's `Makefile` (`CFLAGS += ...`). Cooja
  splits the make line on spaces without a shell, so a quoted
  `OTA_EXTRA_CFLAGS` value with several flags breaks.

Then run Cooja headless:

```bash
contiki-ng/tools/cooja/gradlew -p contiki-ng/tools/cooja run \
  --args="--no-gui --contiki=$PWD/contiki-ng --logdir=<out> <copy>/ota-sim.csc"
.venv/bin/python ota-sim/analyze.py <out>/COOJA.testlog --csv <out>/nodes.csv > <run>/summary.txt
python3 scripts/summarize_multiseed.py Baseline=<run_b1> ... OTA-TSCH=<run_o1> ...
```

Phase-by-phase design notes and evidence: `docs/notes/phase1-…` to
`docs/notes/phase9-ota-sched-tsch-v8.md`.

## 7. Extended validation (seeds 6–20)

Same scenario and method as section 5, with 15 further seeds (6–20).
Each run was built and run from its own copy of `ota-sim/` with
`scripts/run_seed.sh` (Contiki-NG at the pinned submodule revision,
Cooja at its pinned revision, OpenJDK 25). The copy method again
reproduced the seed-1 v8 result exactly (49/49, 2786.9 s). The tracked
`.csc` was not modified. Per-run `analyze.py` summaries and the
`summarize_multiseed.py` output are in `docs/results/multiseed-seeds6-20/`.

Per run (ALL DONE after the update start; "cap" = not done at 14400 s):

| Seed | Baseline verified | Baseline ALL DONE | Baseline radio-on | OTA-TSCH verified | OTA-TSCH ALL DONE | OTA-TSCH radio-on |
|---|---|---|---|---|---|---|
| 6 | 49/49 | 7650.9 s | 28,145 s | 49/49 | 3473.2 s | 21,555 s |
| 7 | 49/49 | 8750.2 s | 35,887 s | 49/49 | 6968.8 s | 25,521 s |
| 8 | 24/49 | cap | 150,604 s* | 49/49 | 3735.5 s | 21,529 s |
| 9 | 38/49 | cap | 75,675 s* | 49/49 | 2790.6 s | 17,530 s |
| 10 | 36/49 | cap | 95,812 s* | 49/49 | 2826.3 s | 19,108 s |
| 11 | 40/49 | cap | 48,256 s* | 49/49 | 2667.6 s | 18,038 s |
| 12 | 35/49 | cap | 70,515 s* | 49/49 | 3737.5 s | 22,360 s |
| 13 | 20/49 | cap | 215,326 s* | 49/49 | 2331.4 s | 14,493 s |
| 14 | 35/49 | cap | 103,617 s* | 49/49 | 4890.2 s | 30,562 s |
| 15 | 38/49 | cap | 55,913 s* | 49/49 | 2306.7 s | 15,200 s |
| 16 | 39/49 | cap | 66,677 s* | 49/49 | 2613.2 s | 18,773 s |
| 17 | 37/49 | cap | 99,202 s* | 49/49 | 2995.1 s | 21,986 s |
| 18 | 44/49 | cap | 42,654 s* | 49/49 | 3354.1 s | 19,136 s |
| 19 | 33/49 | cap | 102,831 s* | **34/49** | cap | 101,195 s* |
| 20 | 37/49 | cap | 59,646 s* | 49/49 | 2457.7 s | 15,973 s |

\* Accumulated until the 14400 s cap without completing.

Seeds 1–20 together:
- **Completion.** OTA-TSCH verified 49/49 in 19 of 20 seeds; the stock
  schedule in 5 of 20 (seeds 1, 2, 3, 6, 7).
- **Speed.** On the five seeds that both complete, OTA-TSCH is
  1.26–2.49x faster (mean 1.99x). Where only OTA-TSCH completes
  (14 seeds), the speedup against the cap is a lower bound of 1.8x to 6.1x.
- **Energy.** On the five seeds that both complete, total radio-on is
  26,829 s for the baseline and 21,272 s for OTA-TSCH on average (-21 %).
- **Stability.** Over seeds 6–20, parentless time in 1800–2400 s is
  5.2 ± 8.1 % with OTA-TSCH and 16.3 ± 9.4 % with the baseline; request
  timeouts drop from 12,190 ± 5,131 to 1,578 ± 1,024.

**Seed 19** is the one failure of OTA-TSCH: it stalls at 34/49, with
24.7 % parentless time in 1800–2400 s, close to the baseline's 33/49 and
24.6 % on the same topology. The cause is traced below.

### Seed 19: cause of the stall

The stalled nodes are not cut off by the topology. Node 36 is one hop from
the BR (22 m) and has 7 neighbours, yet it has no RPL parent from about
1290 s to the end of the run. With the stock schedule the same node is
parentless from about 570 s on.

A rerun of seed 19 with the RPL log level raised to INFO reproduces the v8
run exactly (identical `NET` lines) and shows why:
- Node 36 rejects every candidate parent, the BR included, with
  `Unacceptable rank 128 (Current min 614, MaxRankInc 896)`.
- `acceptable_rank()` in `rpl-dag.c` refuses a parent when the rank through
  it exceeds `min_rank + MaxRankIncrease` (7 × 128). `min_rank` is the
  lowest rank the node ever had in this DODAG version and is never reset,
  because the BR never increments the version (no global repair in the
  whole run).
- The rank through a parent is its rank plus the link ETX (× 128).
  `link-stats` adds a penalty of 12 transmissions to every frame that gets
  no ACK, so a few lost frames push a link's ETX above about 10.8, where
  the rank through the BR (128 + ETX × 128) passes 614 + 896 = 1510.
- In this run the detached nodes never brought those ETX values back down,
  so they stayed detached. Every stalled node logs the same warning, in
  both schedules.
  Over the first 3000 s, seed 19 logs 7,846 such warnings with v8 and
  9,325 with the baseline; seed 1 logs 1,280, and its nodes rejoin.

Check: seed 19 with only `-DRPL_CONF_MAX_RANKINC=0` added (rank-increase
limit off), everything else unchanged:

| Build | Default RPL | `RPL_CONF_MAX_RANKINC=0` |
|---|---|---|
| OTA-TSCH (v8) | 34/49, not done at 14400 s | **49/49, ALL DONE 2849.2 s** |
| Orchestra baseline | 33/49, not done at 14400 s | 36/49, not done at 14400 s |

So the v8 stall in seed 19 comes from the RPL Classic configuration (the
rank-increase limit combined with the no-ACK ETX penalty and a DODAG
version that never changes), not from the OTA schedule. With the limit
off, v8 completes seed 19 in about the same time as its other seeds. The
baseline still stalls without the limit, for the reasons in section 2.

`RPL_CONF_MAX_RANKINC=0` changes the RPL setting of both schedules, so it
is not applied to the benchmark. The tables above use the default RPL
configuration. Per-run summaries of the check are in
`docs/results/seed19-diagnosis/`.

## 8. Additional experiment: RPL rank-increase limit off (seeds 1–20)

Section 7 traced the seed-19 stall to the RPL rank-increase limit. This
experiment repeats all 20 seeds for both schedules with only
`-DRPL_CONF_MAX_RANKINC=0` added to the build (`EXTRA_CFLAGS` in
`scripts/run_seed.sh`); everything else is as in sections 5 and 7. It is an
additional experiment: the tables in sections 4, 5 and 7 keep the default
RPL configuration. Per-run summaries and the comparison are in
`docs/results/rank-limit-off/` (`compare.md` is produced by
`scripts/analysis/compare_rlo.py`).

| Seed | Baseline, default | Baseline, limit off | OTA-TSCH, default | OTA-TSCH, limit off |
|---|---|---|---|---|
| 1 | 49/49, 5585.6 s | 49/49, 8222.7 s | 49/49, 2786.9 s | 49/49, 4143.1 s |
| 2 | 49/49, 8684.7 s | 40/49, cap | 49/49, 4315.6 s | 49/49, 12429.2 s |
| 3 | 49/49, 8747.4 s | 38/49, cap | 49/49, 3518.3 s | 49/49, 3141.2 s |
| 4 | 39/49, cap | 40/49, cap | 49/49, 3149.7 s | 49/49, 3988.9 s |
| 5 | 13/49, cap | 42/49, cap | 49/49, 7943.2 s | 49/49, 5974.4 s |
| 6 | 49/49, 7650.9 s | 49/49, 6953.7 s | 49/49, 3473.2 s | 49/49, 3473.2 s |
| 7 | 49/49, 8750.2 s | 33/49, cap | 49/49, 6968.8 s | 49/49, 2300.4 s |
| 8 | 24/49, cap | 30/49, cap | 49/49, 3735.5 s | 49/49, 3356.0 s |
| 9 | 38/49, cap | 36/49, cap | 49/49, 2790.6 s | 49/49, 2639.6 s |
| 10 | 36/49, cap | 34/49, cap | 49/49, 2826.3 s | 49/49, 3311.9 s |
| 11 | 40/49, cap | 49/49, 6069.0 s | 49/49, 2667.6 s | 49/49, 2329.5 s |
| 12 | 35/49, cap | 30/49, cap | 49/49, 3737.5 s | 49/49, 2619.0 s |
| 13 | 20/49, cap | 29/49, cap | 49/49, 2331.4 s | 49/49, 2997.3 s |
| 14 | 35/49, cap | 34/49, cap | 49/49, 4890.2 s | 49/49, 9378.5 s |
| 15 | 38/49, cap | 38/49, cap | 49/49, 2306.7 s | 49/49, 2956.3 s |
| 16 | 39/49, cap | 36/49, cap | 49/49, 2613.2 s | 49/49, 3003.4 s |
| 17 | 37/49, cap | 36/49, cap | 49/49, 2995.1 s | 49/49, 3030.7 s |
| 18 | 44/49, cap | 44/49, cap | 49/49, 3354.1 s | 49/49, 8867.7 s |
| 19 | 33/49, cap | 36/49, cap | 34/49, cap | 49/49, 2849.2 s |
| 20 | 37/49, cap | 32/49, cap | 49/49, 2457.7 s | 49/49, 2930.2 s |

- **Completion.** With the limit off, OTA-TSCH completes 20/20 seeds
  (19/20 with the default). The baseline completes 3/20 (seeds 1, 6, 11),
  against 5/20 with the default: it loses seeds 2, 3 and 7 and gains
  seed 11. Its mean number of verified nodes is about the same
  (37.75 against 37.6).
- **OTA-TSCH speed.** On the 19 seeds that OTA-TSCH completes in both
  configurations, the limit-off run is faster in 7, slower in 11 and
  identical in 1 (seed 6). The median ALL DONE is unchanged
  (3150 s against 3141 s); the mean rises from 3624 s to 4362 s, driven by
  seeds 2, 14 and 18 (up to 2.9x slower). These three have not been
  traced.
- On the three seeds that both complete with the limit off, OTA-TSCH is
  1.98–2.61x faster.

### Why the baseline loses its parents

Seed 3 of the baseline (limit off) was rerun to 6000 s with RPL and MAC
log levels at INFO and every log line recorded
(`scripts/analysis/noack_class.py`). Each failed unicast frame
(`status 2`, no ACK after 8 transmissions) was classified by the RPL
relation between sender and receiver at that moment:

| Period | Unicast frames | Failed | Failures to a former child | to a neighbour that was never a child | to own parent | Failure rate to own parent | Transmissions spent on failed frames |
|---|---|---|---|---|---|---|---|
| 300–1800 s | 84,910 | 6.2 % | 15.3 % | 83.3 % | 1.0 % | 0.7 % | 33.7 % |
| 1800–2600 s | 38,413 | 8.0 % | 22.6 % | 71.2 % | 4.4 % | 4.2 % | 40.0 % |
| 2600–6000 s | 44,978 | 18.7 % | 44.9 % | 45.9 % | 6.2 % | 13.4 % | 62.4 % |

- Frames to a current child almost always arrive (0.0–0.8 % fail).
  91–98 % of the failures go to a node that is neither the sender's parent
  nor its child at that moment.
- The log has 2208 `source stalled, trying neighbour` events: the
  baseline OTA client falls back to non-parent neighbours (the weak
  default `ota_sched_alt_source_allowed()` returns 1), which OTA-TSCH
  disables while its schedule is installed (section 3).
- From the code of the sender-based storing rule (not verified at slot
  level): a frame to a former child still uses the sender's own unicast
  cell because the route has not expired, but the former child no longer
  listens there; a frame to a neighbour that was never a child has no
  unicast cell and falls back to the common cell, where it contends with
  DIOs, EBs and other fallback traffic.
- After 2600 s, 62 % of all unicast transmissions go to frames that never
  arrive, the failure rate to the node's own parent rises from 0.7 % to
  13.4 %, and parent loss follows (RPL logs show unacceptable links,
  DAO loop detection and parent changes seconds apart).

This is the mechanism of section 2, cause 3, acting in the baseline. It
means part of the baseline's stalls comes from the OTA client's fallback
behaviour, not from Orchestra itself. A baseline run with the fallback
disabled would separate the two; it needs a compile flag in
`ota-sched-default.c` and has not been run.

## 9. Fair client: baseline with the OTA fallback disabled (seeds 1–20)

Section 8 showed that most failed baseline frames come from the OTA
client's fallback to non-parent neighbours, which OTA-TSCH disables
during an update. To separate the schedule from the client, the baseline
was rerun with `-DOTA_DEFAULT_CONF_ALT_SOURCE=0` (new flag in
`ota-sim/ota-sched-default.c`; default 1 keeps the original behaviour),
so its client also requests pages only from the RPL preferred parent.
All three columns use the rank-limit-off configuration of section 8.
No run logged a fallback switch. Data: `docs/results/baseline-no-fallback/`.

| Seed | Orchestra, fallback on | Orchestra, fallback off | OTA-TSCH (v8) | v8 speedup (fallback-off time ÷ v8 time) | radio-on fallback off | radio-on v8 |
|---|---|---|---|---|---|---|
| 1 | 49/49, 8222.7 s | 49/49, 3071.9 s | 49/49, 4143.1 s | 0.74x | 7,862 s | 18,155 s |
| 2 | 40/49, cap | 49/49, 4150.8 s | 49/49, 12429.2 s | 0.33x | 14,299 s | 72,846 s |
| 3 | 38/49, cap | 49/49, 2854.1 s | 49/49, 3141.2 s | 0.91x | 8,835 s | 21,052 s |
| 4 | 40/49, cap | 43/49, cap | 49/49, 3988.9 s |  | 43,190 s | 23,976 s |
| 5 | 42/49, cap | 49/49, 3028.3 s | 49/49, 5974.4 s | 0.51x | 9,817 s | 24,998 s |
| 6 | 49/49, 6953.7 s | 49/49, 5461.1 s | 49/49, 3473.2 s | 1.57x | 12,689 s | 21,555 s |
| 7 | 33/49, cap | 49/49, 2963.3 s | 49/49, 2300.4 s | 1.29x | 8,023 s | 14,970 s |
| 8 | 30/49, cap | 49/49, 3369.5 s | 49/49, 3356.0 s | 1.00x | 8,939 s | 22,697 s |
| 9 | 36/49, cap | 49/49, 3625.9 s | 49/49, 2639.6 s | 1.37x | 9,917 s | 17,494 s |
| 10 | 34/49, cap | 49/49, 3194.0 s | 49/49, 3311.9 s | 0.96x | 9,071 s | 21,533 s |
| 11 | 49/49, 6069.0 s | 49/49, 3747.8 s | 49/49, 2329.5 s | 1.61x | 10,384 s | 15,248 s |
| 12 | 30/49, cap | 49/49, 8434.6 s | 49/49, 2619.0 s | 3.22x | 25,020 s | 16,694 s |
| 13 | 29/49, cap | 49/49, 2963.8 s | 49/49, 2997.3 s | 0.99x | 7,898 s | 17,338 s |
| 14 | 34/49, cap | 42/49, cap | 49/49, 9378.5 s |  | 39,163 s | 42,729 s |
| 15 | 38/49, cap | 49/49, 2954.1 s | 49/49, 2956.3 s | 1.00x | 12,175 s | 18,463 s |
| 16 | 36/49, cap | 49/49, 3679.1 s | 49/49, 3003.4 s | 1.22x | 10,587 s | 21,739 s |
| 17 | 36/49, cap | 49/49, 3059.0 s | 49/49, 3030.7 s | 1.01x | 10,213 s | 20,900 s |
| 18 | 44/49, cap | 49/49, 3256.2 s | 49/49, 8867.7 s | 0.37x | 8,543 s | 31,851 s |
| 19 | 36/49, cap | 49/49, 3685.6 s | 49/49, 2849.2 s | 1.29x | 10,646 s | 17,260 s |
| 20 | 32/49, cap | 49/49, 2918.1 s | 49/49, 2930.2 s | 1.00x | 8,546 s | 20,492 s |

- **Completion.** With the same client rule, the stock schedule verifies
  49/49 in 18 of 20 seeds (3 of 20 with the fallback on); OTA-TSCH in
  20 of 20. The baseline still stalls on seeds 4 (43/49) and 14 (42/49).
- **Speed.** On the 18 seeds both complete, OTA-TSCH's speedup is
  1.13x on average and 1.00x at the median (0.33–3.22x); it is faster on
  9 seeds and slower on 9. Mean ALL DONE is 3690 s for the baseline and
  4020 s for OTA-TSCH.
- **Energy.** On those 18 seeds, total radio-on time averages 10,748 s
  for the baseline and 23,071 s for OTA-TSCH; the radio duty cycle over
  all seeds is 5.9 % against 12.0 %. The extra OTA slotframe and its RX
  windows are the likely cost (not measured separately).
- **Stability.** Parentless time in 1800–2400 s averages 2.5 % for the
  baseline without fallback, 4.7 % for OTA-TSCH and 15.9 % for the
  baseline with fallback.

Consequence for the comparison in sections 5–8: the large completion and
speed gaps there are measured against a baseline whose OTA client uses the
fallback. With an equal client rule, and in this RPL configuration, the
remaining advantage of OTA-TSCH is completion on the two hardest seeds; it
is not faster on the median and uses about twice the radio-on time. The
same fair comparison with the default RPL configuration has not been run.

## 10. Fair client with the default RPL configuration (seeds 1–20)

The comparison of section 9 repeated with the default RPL configuration
used by sections 4, 5 and 7: the baseline is built with only
`-DOTA_DEFAULT_CONF_ALT_SOURCE=0`; OTA-TSCH is not rerun (seeds 1–5 from
section 5, seeds 6–20 from section 7). No baseline run logged a fallback
switch. Data: `docs/results/baseline-no-fallback-default/`
(`compare.md` from `scripts/analysis/compare_nofbdef.py`).

| Seed | Orchestra, fallback on | Orchestra, fallback off | OTA-TSCH (v8) | v8 speedup (fallback-off time ÷ v8 time) | radio-on fallback off | radio-on v8 |
|---|---|---|---|---|---|---|
| 1 | 49/49, 5585.6 s | 49/49, 3596.3 s | 49/49, 2786.9 s | 1.29x | 10,179 s | 17,841 s |
| 2 | 49/49, 8684.7 s | 49/49, 2705.4 s | 49/49, 4315.6 s | 0.63x | 8,396 s | 22,612 s |
| 3 | 49/49, 8747.4 s | 49/49, 2117.6 s | 49/49, 3518.3 s | 0.60x | 7,086 s | 18,830 s |
| 4 | 39/49, cap | 34/49, cap | 49/49, 3149.7 s |  | 76,391 s | 21,667 s |
| 5 | 13/49, cap | 49/49, 9687.8 s | 49/49, 7943.2 s | 1.22x | 25,426 s | 34,480 s |
| 6 | 49/49, 7650.9 s | 49/49, 5461.1 s | 49/49, 3473.2 s | 1.57x | 12,689 s | 21,555 s |
| 7 | 49/49, 8750.2 s | 49/49, 3052.4 s | 49/49, 6968.8 s | 0.44x | 8,325 s | 25,521 s |
| 8 | 24/49, cap | 49/49, 2973.6 s | 49/49, 3735.5 s | 0.80x | 8,211 s | 21,529 s |
| 9 | 38/49, cap | 49/49, 3296.0 s | 49/49, 2790.6 s | 1.18x | 8,671 s | 17,530 s |
| 10 | 36/49, cap | 49/49, 3395.5 s | 49/49, 2826.3 s | 1.20x | 9,036 s | 19,108 s |
| 11 | 40/49, cap | 49/49, 3115.1 s | 49/49, 2667.6 s | 1.17x | 9,296 s | 18,038 s |
| 12 | 35/49, cap | 49/49, 3526.0 s | 49/49, 3737.5 s | 0.94x | 11,806 s | 22,360 s |
| 13 | 20/49, cap | 49/49, 3034.2 s | 49/49, 2331.4 s | 1.30x | 8,064 s | 14,493 s |
| 14 | 35/49, cap | 31/49, cap | 49/49, 4890.2 s |  | 134,500 s | 30,562 s |
| 15 | 38/49, cap | 49/49, 3612.2 s | 49/49, 2306.7 s | 1.57x | 9,657 s | 15,200 s |
| 16 | 39/49, cap | 49/49, 3568.8 s | 49/49, 2613.2 s | 1.37x | 9,977 s | 18,773 s |
| 17 | 37/49, cap | 49/49, 2979.8 s | 49/49, 2995.1 s | 0.99x | 9,802 s | 21,986 s |
| 18 | 44/49, cap | 49/49, 3256.2 s | 49/49, 3354.1 s | 0.97x | 8,543 s | 19,136 s |
| 19 | 33/49, cap | 49/49, 4865.6 s | 34/49, cap |  | 15,237 s | 101,195 s |
| 20 | 37/49, cap | 49/49, 2976.4 s | 49/49, 2457.7 s | 1.21x | 9,229 s | 15,973 s |

- **Completion.** Baseline without fallback 18/20 (stalls on seeds 4 and
  14), OTA-TSCH 19/20 (stalls on seed 19, section 7), baseline with
  fallback 5/20.
- **Speed.** On the 17 seeds both complete, OTA-TSCH's speedup is 1.09x
  on average and 1.18x at the median (0.44–1.57x); it is faster on 10
  seeds and slower on 7. Mean ALL DONE is 3668 s for the baseline and
  3578 s for OTA-TSCH.
- **Energy.** On those 17 seeds, total radio-on time averages 10,258 s for
  the baseline and 20,292 s for OTA-TSCH, about twice as much.

Sections 9 and 10 agree: against a baseline whose OTA client follows the
same parent-only rule, OTA-TSCH's speed advantage is small (median
1.0–1.2x) and its radio-on time is about twice as high; the completion
difference is one or two seeds out of twenty. The large gaps of sections
5 and 7 measure the baseline client's fallback as much as the schedule.
