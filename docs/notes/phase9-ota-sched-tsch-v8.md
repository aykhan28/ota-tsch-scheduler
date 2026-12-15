# Phase 9: uplink-loss classification and OTA scheduler v8

## Step 1: classification of lost uplink frames (v7, 300-650 s)

Method: the Phase 7 passive radio-medium observer (a temporary Cooja script
that logs every transmission with its channel, start/end time, `dst` and `itf`
sets and frame bytes) was attached to an unchanged v7 build, and the run was
bounded at 650 s. The `ota-sim.csc` change was reverted after the run.

Every unicast data frame sent by nodes 41, 44 and 5 between 300 and 650 s
whose receiver did not send an ACK in the same slot was classified as lost
(1081 lost, 198 acknowledged). A lost frame is attributed to every other
transmission that overlaps it in time on the same physical channel and whose
sender is within the 100 m interference range of the receiver.

The cell of each frame was reconstructed from the slot number:
- the common cell: slotframe 31, timeslot 0, offset 0;
- the EB cell: offset 1;
- the OTA plane: offsets 0/1 outside the common cell;
- Orchestra unicast cells: offsets 2..15.

Calibration was unanimous:
- 410/410 broadcasts fall on the common cell;
- 1405 channel votes agree on the ASN offset;
- 171/171 keep-alive/DAO frames match the sender-based unicast timeslot.

Frame kinds come from the payload: the OTA UDP header with its type byte,
RPL ICMP codes, or keep-alive (an empty data frame).

| Category (first match wins) | Lost frames | Node 5 | Node 41 | Node 44 |
|---|---:|---:|---:|---:|
| OTA frames (REQ/DATA/ANNOUNCE/NOTREADY) on the common cell | **929 (85.9 %)** | 518 | 38 | 373 |
| OTA REQ/DONE on Orchestra unicast cells | 6 (0.6 %) | 0 | 6 | 0 |
| Offset-1 OTA vs EB | 3 (0.3 %) | 0 | 3 | 0 |
| OTA vs OTA on offsets 0/1 | 42 (3.9 %) | 0 | 42 | 0 |
| Orchestra-to-Orchestra only (DIO/DAO/KA/DIS) | 50 (4.6 %) | 26 | 1 | 23 |
| No co-channel transmitter (receiver not listening) | 51 (4.7 %) | 6 | 45 | 0 |

The lost frames themselves were:
- 589 OTA REQs (nodes 5 and 44 were parentless or switching sources and sent
  their requests on the common cell);
- 136 keep-alives;
- 128 DIOs;
- 113 DAOs, all on the common cell;
- 78 OTA data frames sent by 41 on offset 1.

**What the common cell carries.** Between 300 and 650 s it carried 7627 frames:
- OTA traffic, 75 %: 4503 OTA REQs, 929 OTA DATA, 259 ANNOUNCE and 40 NOTREADY;
- RPL and TSCH traffic: 1576 DIOs, 179 keep-alives, 132 DAOs and 9 DIS.

**Where the OTA REQs on the common cell went:**
- 4139 (92 %) to a **non-parent neighbour**;
- 332 from parentless senders;
- 32 to the RPL parent.

The client's source fallback causes this. `pick_source()` in `ota.c` switches
to another IPv6 neighbour after `OTA_STALL_LIMIT` (6) NOTREADY replies or
timeouts. NOTREADY replies are normal in a pipelined tree: the parent has not
finished the page yet.

The scheduler has no cell towards a non-parent neighbour, so all of this
traffic goes through the common cell (1 slot in 31):
- the request;
- the NOTREADY or DATA replies;
- the requests of parentless nodes.

That cell is also the only path for DIOs, for keep-alives before a dedicated
cell exists, and for DAOs to a parent that does not yet know the child. Nodes
44 and 5 lose their parent exactly in this window: 44 cycles between parents
29 and 9 with rank 1084..1495 and is parentless from 450 s.

An independent agy pass (`logs/phase9_uplink_loss_class.json`) re-checked six
examples against the raw records, and all six matched.

**Ranking of the hypotheses given for Phase 9:**
1. **Fallback (non-parent) OTA REQs on the common cell, plus their replies:**
   dominant (86 %).
2. Child-to-parent OTA REQ/DONE on Orchestra unicast cells: 0.6 %.
3. Offset-1 OTA data vs EB: 0.3 %.
4. Pure Orchestra-to-Orchestra collisions: 4.6 %.

The baseline has these collisions too. They come from DIOs/DAOs of 5 and 44's
neighbours on the common cell.

## Step 2: v8 design

The classification changes the plan in the Phase 9 brief:
- Moving the parent-child REQ/DONE onto the OTA slotframe would address 0.6 %
  of the losses.
- The traffic that has to leave the shared cell is OTA traffic between
  **non-tree neighbours**.

DONE is routed multi-hop to the border router, so it is not a parent-child
frame either. It is sent once per verified node (with 10-20 s retries until
acknowledged) and is negligible in volume.

v8 therefore confines OTA traffic to tree edges while the OTA schedule is
installed:
- **New scheduler hook** `uint8_t ota_sched_alt_source_allowed(void)` in
  `ota-sched.h`.
  - `ota.c`'s `pick_source()` asks it first. A return value of 0 makes the
    client request pages only from the RPL preferred parent, and it waits
    (1 s polls) while it has no parent.
  - The weak default in `ota-sched-default.c` returns 1, so the baseline
    client behaviour is unchanged.
- **`ota-sched-tsch.c`** implements it as
  `OTA_SCHED_CONF_ALT_SOURCE || !sched_active`, with a default of 0:
  - no fallback while the OTA schedule is active;
  - the v7 behaviour returns with `-DOTA_SCHED_CONF_ALT_SOURCE=1`.
- **Unchanged from v7:**
  - dual OTA offsets `parent_id & 1`;
  - spread candidates `(7 id + 5 k) % 17`;
  - at most 2 TX cells per parent;
  - the per-child busy mask (`orch_hit=0`, `uncovered=0`);
  - early RX shutdown, the parent-loss guard, and teardown in
    `ota_sched_update_end()`;
  - `OTA_ENABLE_UPLINK_WATCHDOG=0`;
  - a stock `project-conf.h`.

The OTA plane then carries:
- downstream OTA traffic (DATA and NOTREADY) in the OTA slotframe on offsets
  0/1;
- upstream REQs in the child's own Orchestra unicast TX cell, which collided in
  0.6 % of the losses;
- multicast ANNOUNCE (Trickle) on the common cell.

The common cell is left for:
- RPL (DIO, DIS, DAO before a dedicated cell exists);
- multicast ANNOUNCE;
- the requests of nodes whose parent is not yet in their neighbour table.
  The scheduler has no such case once a parent exists.

Not done, and why:
- A separate upstream OTA cell (child TX to parent RX) would take a second
  timeslot from the 17-slot period, which is already shared with the
  per-child busy masks of up to 13 neighbours. It would remove a cause that
  is 0.6 % of the measured losses.
- Changing the EB offset would need changes to the stock Orchestra
  configuration. EB collisions are 0.3 % of the losses.
- `OTA_CHANNEL_SET` / more OTA offsets: offsets 2..15 belong to Orchestra
  unicast RX (sender-based), and Phase 7 proved that reusing them causes
  hidden-terminal uplink losses.

Builds (`logs/phase9_build_v8.log`) had 0 errors and 0 warnings. These were
also built: the DIAG + `OTA_SCHED_CONF_ALT_SOURCE=1` variant, and the baseline
configuration (`OTA_SCHED_TSCH=0`, weak hook only).

## Step 3: results

### test-small.csc (9 nodes)

| | v7 | v8 |
|---|---|---|
| Verified | 9/9 | 9/9 |
| BR ALL DONE | 132.0 s | 132.0 s |
| Per-node OTA time min/median/max | 24.3 / 68.4 / 101.8 s | 24.3 / 68.4 / 101.8 s |
| Request timeouts | 0 | 0 |
| Duty cycle avg (max) | 12.13 % (14.28 %) | 12.13 % (14.28 %) |
| `orch_hit` / `uncovered` | 0 / 0 | 0 / 0 (22 schedules) |

The small topology never triggers a source switch (0 "source stalled" lines),
so v8 is identical to v7 there.

### ota-sim.csc (50 nodes, 180 KB, 7200 s cap)

The run ended by itself when the border router reported ALL DONE; the cap
was never reached. Metrics come from `analyze.py`
(`logs/phase9_ota_sim_v8_summary.txt`) and from the same parentless/Energest
scripts used in Phases 6 to 8.

**How to read the duty and radio-on rows:**
- **Parentless** is the share of non-root STATUS lines with no RPL parent,
  measured over 1800-2400 s.
- **Duty** and **radio-on** are Energest Rx+Tx of the 49 non-root nodes, from
  300 s to the end of the run.
- The baseline and v8 runs stop shortly after ALL DONE (at 5920 s and
  3115 s). Their radio-on figures therefore cover exactly one complete update.
- The runs that did not complete (v5_nowd, v6, v7) were cut at 7200 s.

| Metric | Baseline | v5_nowd | v6 | v7 | **v8** |
|---|---|---|---|---|---|
| Verified | 49/49 | 42/49 | 41/49 | 45/49 | **49/49** |
| BR ALL DONE (after update start) | 5585.6 s | — | — | — | **2786.9 s** |
| Last node verified (sim time) | 5885.5 s | — | — | 6988.3 s | **3086.8 s** |
| Per-node OTA time median / max | 3028 / 5346 s | 1409 / 2063 s | 2632 / 6777 s | 2878 / 6661 s | **2439 / 2739 s** |
| Parentless (1800-2400 s) | 9.3 % | 12.1 % | 2.4 % | 11.3 % | **0.0 %** |
| Radio duty (300 s to end of run) | 6.35 % | 8.87 % | 10.11 % | 10.37 % | 12.91 % |
| Total radio-on, 49 nodes | 17,540 s | 29,983 s | 34,172 s | 35,071 s | **17,841 s** |
| Request timeouts | — | — | 10,216 | 11,838 | 1,011 |
| Source switches ("source stalled") | 2,631 | — | — | 2,615 | 0 |

Additional checks on the v8 run:
- 0 watchdog firings, 0 "leaving the network", 0 "DAO max rtx".
- 177 installed schedules, all with `orch_hit=0`.
- 15,421 NOTREADY replies: children now wait for their parent instead of
  leaving it. NOTREADY is sent on the OTA plane.
- `analyze.py` reports the update-window duty as 12.37 % on average and
  19.63 % at most.

**Comparison with the baseline:**
- v8 completes the same 180 KB update in **2.0x less time**: ALL DONE at
  2786.9 s instead of 5585.6 s, and the slowest node takes 2739 s instead of
  5346 s.
- It uses about the same total radio-on time: 17,841 s against 17,540 s
  (+1.7 %). Its duty cycle is twice as high, but over half the time.
- No node lost its parent after 600 s.

The median per-node time (2439 s) is higher than v5_nowd's 1409 s, and the
spread is narrow (1993 to 2739 s). Without fallback, the whole tree advances
as a pipeline, page by page behind its parent. In v5_nowd fast nodes finished
early and seven nodes never finished.

## Conclusion

- The remaining failures of v6 and v7 were not caused by the OTA data plane
  itself. They were caused by the OTA client's non-parent source fallback,
  which put requests and their replies on the single shared Orchestra cell.
  That cell is also the only path for DIOs and for initial DAOs and
  keep-alives.
- Confining OTA traffic to tree edges removes 86 % of the measured uplink
  losses.
- With the Orchestra-orthogonal OTA plane of v7 (offsets 0/1, zero RX
  preemption), v8 is the first OTA-aware schedule that reaches **49/49**:
  - it finishes **2.0x faster** than the stock Orchestra baseline;
  - it keeps every node attached;
  - its total radio-on time is within 2 % of the baseline's.

## Reproduction

- Build: `make -C ota-sim TARGET=cooja > logs/phase9_build_v8.log 2>&1`
- v7 client behaviour (with source fallback):
  `-DOTA_SCHED_CONF_ALT_SOURCE=1`, passed through `OTA_EXTRA_CFLAGS` in the
  `.csc` make command.
- The Step 1 observer was a temporary `.csc` script (Phase 7 method), with the
  window set to 300-650 s and nodes 41/44/5 plus their parents watched. It is
  not part of the repository.
