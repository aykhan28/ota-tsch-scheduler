# Phase 7: slot-level collision proof and v6 (Orchestra-orthogonal OTA channel)

## Summary

1. **Proof.** The Phase 6 trigger (frame loss on node 35's uplink to node 9 at
   ~770 s) is a co-channel collision at node 9 with **node 32's OTA chunks to
   its child 23**. Node 32 is 64.5 m from node 9: inside its interference
   range (100 m), outside its transmission range (50 m), so 32 and 9 are not
   neighbours. Of the 62 frames 35 sent to 9 between 700 and 820 s, all 37
   unacknowledged frames overlap in time with a transmission on the same
   physical channel from a node within 100 m of 9; none of the 25
   acknowledged frames does. 32 -> 23 is the first (769.471 s) and dominant
   colliding flow (29 frames).
2. **Correction of Phase 6.** In sender-based Orchestra a node *receives* on
   its own channel offset; the sender uses the receiver's offset. The 35 -> 9
   uplink therefore uses (timeslot 1, offset `orch_ch(9)` = 11), not offset 9.
   The Phase 6 candidate (33 -> 49 on offset 9) is on another channel in every
   checked slot and is ruled out.
3. **v6** sends every OTA frame on one channel offset that Orchestra never
   uses outside the common cell. This removes the proven OTA-to-Orchestra
   collision (the 35 subtree now verifies; parentless 1800–2400 s drops from
   12.1 % to 2.4 %), but concentrates all OTA flows on one offset: OTA-to-OTA
   hidden-terminal collisions grow (10 216 request timeouts vs 2533), the
   median per-node OTA time rises to 2632 s and 41/49 nodes verify by 7200 s
   (v5 without watchdog: 42/49). **49/49 is not reached.**

## Step 1: slot-level evidence

### Method

- `ota-sim.csc`, seed 1, build v5 (watchdog off) with `OTA_SCHED_CONF_DIAG=1`,
  stopped at 850 s. The DIAG trace reproduces Phase 6 exactly (35 -> 9 ETX
  128, 346, 761, 883 at 745, 775, 805, 829 s).
- Instead of `TSCH_LOG_CONF_PER_SLOT` (fixed to 0 in the stock
  `project-conf.h`, and its output would be dropped by the csc log filter),
  the simulation script registered a passive observer on the Cooja radio
  medium (`RadioMedium.getRadioTransmissionTriggers()`,
  `getLastConnection()`). For every transmission between 600 and 850 s that
  involves node 9, 33, 35 or 49 (as source, destination or interfered radio)
  it logged start/end time, source, physical channel, receivers, interfered
  radios and the first 24 frame bytes (44 043 records). The observer and the
  850 s timeout were added to `ota-sim.csc` for this run only; the file was
  restored with `git checkout`.
- Frame decoding: FCF, sequence number, PAN ID, then the 8-byte destination
  address; the Cooja mote ID is the low address bytes.
- Timeslot calibration: the 41 frames 35 sent to 9 before 745 s all map to one
  ASN offset with ts = ASN mod 17 = 1. The absolute channel offset is not
  identifiable this way (only physical channels are), so the analysis uses
  physical channels.
- UDGM semantics (`radiomediums/UDGM.java:176-243`): a receiver that starts
  receiving is a destination; a later transmitter inside the interference
  range corrupts that reception but is recorded only in the *new*
  connection's interfered set. A collision therefore appears as "9 is a
  destination of 35's frame, and another transmission on the same channel
  overlaps it in time".

### Result (700–820 s, frames 35 -> 9)

| 10 s window | 700–750 | 760 | 770 | 780 | 790 | 800 | 810 |
|---|---|---|---|---|---|---|---|
| frames | 17 | 6 | 9 | 7 | 10 | 11 | 2 |
| acknowledged | 17 | 3 | 2 | 2 | 0 | 1 | 0 |
| same-channel overlap within 100 m of 9 | 0 | 3 | 7 | 5 | 10 | 10 | 2 |

Totals: 62 frames, 25 acknowledged (0 with overlap), 37 not acknowledged (37
with overlap). Overlapping transmitters: 32 -> 23 (29 frames, first at
769.471 s, 107-byte OTA chunks); after 805 s, when 35 has lost
`orchestra_parent_knows_us` and sends on the common cell, various common-cell
frames (46, 38, 49, 48, 50, ...).

Independent check by agy (`logs/phase7_slot_collision.json`, read-only
grep over the raw records): 10/10 sampled failed slots contain 32 -> 23 on
the same physical channel as 35 -> 9; 0/6 sampled acknowledged slots contain
any same-channel transmission.

Why the onset is at ~765 s: node 23 (RPL child of 32) waited at page 20 from
627 to 747 s until 32 had newer pages; from ~765 s 32 streams chunks to 23
(81–109 frames per 10 s) in its OTA TX cells [1, 11] on `orch_ch(23)` = 11,
which equals `orch_ch(9)`. Timeslot 1 is node 35's Orchestra slot, where node
9 listens on offset 11 for 35's uplink.

Alternatives excluded by the same data: 35 and 9 stay time-synchronized
(constant in-slot TX offset); node 9 is idle in the slot before every lost
frame (no slot overrun); TSCH bursts are disabled
(`TSCH_BURST_MAX_LEN` = 0); node 9 keeps acknowledging all frames from its
own parent.

### Why a 1-hop neighbour rule cannot prevent it

The colliding transmitter (32) is 64.5 m from the victim receiver (9) and
81.3 m from the uplink sender (35). Neither is a neighbour of 32 (50 m range),
so 32 cannot learn their slots or channels from its neighbour table. In this
topology a node has 7.4 neighbours within 50 m on average but 24.3 nodes
within 100 m. v6 therefore does not use neighbour-based slot or channel
exclusion.

## Step 2: v6 design (`ota-sim/ota-sched-tsch.c`)

- **Orthogonal OTA channel.** All OTA cells (TX and RX) and all OTA frames use
  `OTA_SCHED_CH` = `ORCHESTRA_DEFAULT_COMMON_CHANNEL_OFFSET` (0). Orchestra
  uses offset 1 for EBs, 2..15 for unicast, and offset 0 only in the common
  cell (timeslot 0 of the 31-slot common slotframe, ASN mod 31 = 0). At those
  ASNs the common cell (TX|RX, handle 3) wins over every OTA cell (handle 10)
  on every node (`tsch-schedule.c:461-476`), so no OTA frame is sent there.
  OTA frames thus never share a physical channel with an Orchestra frame,
  independent of topology. Parent TX and child RX use the same constant.
- **Child busy mask.** Since the child no longer receives OTA frames on its own
  Orchestra offset, a frame must not be sent in a slot in which the child is
  in one of its own Orchestra cells (the v5 draft failure: failed attempts on
  the shared TX cell, TSCH backoff, blocked queue head). Per child the parent
  keeps `child_busy` = the child's Orchestra slot plus the Orchestra slots of
  all route destinations whose next hop is the child (storing-mode route
  table: a superset of the child's own children). `rule_select_packet()`
  binds a frame to an OTA TX cell outside that mask (wildcard if all cells are
  usable); if none is usable the frame stays on Orchestra unicast. The
  `schedule:` log line reports `ota_ch` and the number of `uncovered`
  children.
- Unchanged: aligned 17-slot OTA slotframe, `orch_hit=0`, parent-loss guard,
  early RX shutdown, `OTA_ENABLE_UPLINK_WATCHDOG=0`, `OTA_SCHED_CONF_DIAG=0`,
  stock `project-conf.h`. `OTA_SCHED_CONF_CH` overrides the offset.

Builds (default and DIAG): 0 errors, 0 warnings.

## Step 3: results

### test-small.csc (1 BR + 9 nodes, 16 KB)

| Build | Verified | BR ALL DONE | Median / max per-node OTA | Timeouts | Duty avg / max |
|---|---|---|---|---|---|
| v5 | 9/9 | 148.7 s | 66.8 / 71.9 s | 0 | 10.50 / 14.20 % |
| **v6** | **9/9** | 226.5 s | 69.2 / 96.7 s | **0** | 8.01 / 10.72 % |

0 timeouts, 0 CRC errors, `orch_hit=0` and `uncovered=0` in all 22
installations: parent TX and child RX cells match and no head-of-line stall
occurs. The longer BR ALL DONE is due to node 6, which associates with TSCH
only at ~480 s (before that it has no neighbours) and then needs 23.8 s.

### ota-sim.csc (50 nodes, 180 KB, seed 1), bounded to 7200 s

The timeout was set to 7200 s for the run and restored to 25200 s afterwards.
Metrics as in Phases 5–6 (t <= 7200 s; parentless = non-root STATUS lines
without RPL parent; radio duty = mean Energest Rx+Tx of the 49 non-root nodes
over 300–7200 s).

| Metric | Baseline | v2 | v5 | v5, watchdog off | **v6** |
|---|---|---|---|---|---|
| Verified at t <= 7200 s | **49/49** | 24/49 | 8/49 | 42/49 | 41/49 |
| BR ALL DONE | **5585.6 s** | — | — | — | — |
| Median per-node OTA time (verified) | 3028 s | 855 s | 1321 s | **1409 s** | 2632 s |
| Max per-node OTA time (verified) | — | — | 1331 s | 2063 s | 6777 s |
| Parentless STATUS lines, 1800–2400 s | 9 % | 40 % | 73 % | 12.1 % | **2.4 %** |
| Radio duty 300–7200 s | 6.35 % | 16.99 % | 40.03 % | 8.87 % | 10.11 % (9.80 / 0.31) |
| Request timeouts (total) | — | — | 11 | 2533 | 10 216 |
| Unverified nodes | — | — | 41 | 24 26 35 39 41 44 50 | 7 13 17 18 25 37 42 45 |

v6 parentless share over time: 0 % (0–1200 s), 1.1 %, 2.4 %, 5.0 %, 8.5 %,
14.3 % (3600 s), then 9–12 %.

### Remaining failures in v6

- **OTA-to-OTA collisions (proven at schedule level for node 18).** Node 18
  never loses its parent (34) but is stuck at page 1 until ~3000 s and ends at
  146/180 with 1046 timeouts. Its only OTA TX cell from 34 is timeslot 11.
  Node 32, 20.1 m from 18 (inside the transmission range), has OTA TX cells
  [1, 11] for its two children from 327 s on; node 9 (69.3 m) used cell 11
  until ~1990 s. In v6 all of them transmit on offset 0, so 32's chunks hit
  18 in every slotframe in which both parents have data. In v5 the two flows
  used the children's different Orchestra offsets.
- **Late detachment of the subtree 36 -> 45 -> 42 -> {7, 13, 25}** (first
  parent losses at 3093–3457 s; 7, 13, 25, 42 stall at 169–177 of 180 pages).
  Not yet diagnosed at slot level.
- Node 17 (child of 23) stalls at 52 pages with 25 % parentless lines.
- Node 37 never joins the DODAG (one neighbour, no parent); it joined at
  1505 s in the v5 run without watchdog, so this is an edge-node formation
  effect, not an OTA cell effect.

## Conclusion

The slot-level data proves the v5 failure mechanism: an OTA parent reused the
Orchestra receive channel of a node outside its neighbourhood, in the very
timeslot in which that node received a child's uplink. A channel offset
reserved for OTA removes that class of collision (v6: no early subtree
collapse, 2.4 % parentless), but one shared OTA channel turns independent OTA
flows into hidden terminals of each other. Neither v5 (watchdog off) nor v6
reaches 49/49 in 7200 s.

## Recommended next step

Keep OTA traffic off the Orchestra unicast offsets while separating OTA flows
from each other, without signalling:

1. Spread OTA flows in time instead of frequency: derive the parent's TX
   cells from its ID so that parents within interference range rarely share a
   timeslot, e.g. choose among candidates the ones not used by the
   deterministic first-K candidates of every neighbour that is itself an OTA
   parent (the neighbour IDs are known; their candidate permutation is a
   function of the ID only).
2. Alternatively alternate the OTA offset between 0 and 1 by parent ID parity
   (offset 1 carries only EBs, which win at the transmitter and occur in at
   most 1 of 397 slots per neighbour), halving OTA-to-OTA overlap.
3. Instrument one v6 run with the radio-medium observer around 3000–3500 s
   for the 36 -> 45 -> 42 subtree before changing the design again.
