# Phase 1: OTA-aware TSCH scheduler (v1 prototype)

## Verified integration facts

- Orchestra assigns slotframe handles by rule index (`orchestra.c:199-204`,
  `all_rules[i]->init(i)`). Baseline rules: EB (397, handle 0), unicast
  rpl_storing sender-based (17, handle 1), default common (31, handle 2).
  With the OTA rule inserted at index 1, the handles become EB 0, unicast 2,
  common 3. The OTA rule creates no slotframe at init.
- `TSCH_WITH_LINK_SELECTOR` is 1 with Orchestra. `orchestra_callback_packet_ready()`
  tags every packet with `PACKETBUF_ATTR_TSCH_SLOTFRAME/TIMESLOT` from the
  first matching rule; `tsch_queue_get_packet_for_nbr()` only hands a packet
  to a link whose slotframe/timeslot match (0xffff = wildcard). An extra
  slotframe therefore can never carry Orchestra-tagged packets: steering
  requires an Orchestra rule placed before the unicast rule.
- All Orchestra links use `tsch_broadcast_address`, so `tx_links_count` stays 0
  and a broadcast-addressed TX link in another slotframe can pick any unicast
  packet tagged for it (`tsch_queue_get_unicast_packet_for_any()`).
- Link priority on overlapping timeslots (`tsch_schedule_get_next_active_link()`):
  TX beats RX; among the same type the lower slotframe handle wins; an idle TX
  link falls back to an overlapping RX backup link.
- Only one link per timeslot is allowed within one slotframe.
- `sicslowpan.c:set_packet_attrs()` sets `PACKETBUF_ATTR_NETWORK_ID` (IPv6
  next header) and `PACKETBUF_ATTR_CHANNEL` (min of UDP ports) because
  Orchestra registers a netstack sniffer. Link-local OTA messages have no RPL
  HBH option; routed DONE/DONE_ACK do.
- RPL Classic resets the DIO trickle timer on parent switches but not on rank
  changes (`rpl-dag.c:876-883`), so a child's view of its parent's rank can be
  stale for up to Imax.
- `tsch-stale-watchdog.c` treated a packet tagged with timeslot 0xffff as
  bound to a missing link and dropped it; it now treats 0xffff as a wildcard,
  consistent with the TSCH link selector.

## v1 design

See the header comment of `ota-sim/ota-sched-tsch.c`. Summary:

| Parameter | Value |
|---|---|
| Slotframe handle / length | 10 / 7 (coprime with 397, 17, 31) |
| Cells per sender | 2 TX (children install 2 matching RX) |
| Timeslot | `(level * 2 + k) % 7`, `level = DAG_RANK(rank)` |
| Channel offset | `2 + (sender_node_id % 14)` |
| Refresh | every 2 s while the update is active |
| Steered traffic | link-local UDP 7700 frames to a direct RPL child |

Known limitations:
- A fallback requester that is not our RPL child is served over Orchestra
  cells (unchanged behaviour); a former child that still has a stale route
  entry but listens to a new parent may miss OTA-tagged frames until the
  route expires.
- Level staggering uses `DAG_RANK` (ETX-weighted), not true hop count; TX/RX
  timeslot conflicts at a node are resolved in favour of RX.
- No change to `ota.c`: no explicit coordination message between parent and
  child, so a rank change opens a short (one DIO Imin) mismatch window.

## test-small.csc results (1 BR + 9 nodes, 16 KB)

| Metric | Orchestra default | ota-sched-tsch v1 |
|---|---|---|
| Verified nodes | 9/9 | 9/9 |
| BR ALL DONE after update start | 282.1 s | 76.6 s |
| Per-node OTA time min/median/max | 77.6 / 135.6 / 185.4 s | 17.4 / 44.4 / 46.4 s |
| Request timeouts / NOTREADY | 9 / 70 | 0 / 26 |
| Duty cycle avg / max (during update) | 4.47 % / 7.74 % | 14.43 % / 17.65 % |
| Mean / max radio-on time per node (8 nodes with Energest data) | 11.39 s / 21.57 s | 8.81 s / 12.84 s |

The duty-cycle percentage rises because the update window shrinks ~3.3x;
absolute radio-on time per node drops ~23 % (mean) and ~40 % (max).
Node 2's final ENERGY line is missing in both runs (the simulation stops
when the last END is seen), so it is excluded from the radio-on figures.

Follow-ups: nodes that already hold the image keep listening on their RX
cells until the global END (idle-RX cost with stragglers); the deep-node
tail is dominated by late ANNOUNCE/join (~53 s), not by the data plane.
