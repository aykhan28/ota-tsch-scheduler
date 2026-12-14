# Phase 3: topology-stability changes (v3) — negative result

Goal: 49/49 on `ota-sim.csc` (50 nodes, 180 KB, seed 1) by removing rank
churn and the deaf-parent deadlock observed in Phase 2. The goal was not
reached; v3 performs worse than v2 on the 50-node benchmark.

## v3 changes

| Area | Change | File |
|---|---|---|
| Level / DIO | Removed `rpl_reset_dio_timer()` on level changes. TX level = level of the rank carried by the last multicast DIO the node queued (captured in `rule_select_packet()`), so parent TX and child RX change on the same DIO. | `ota-sched-tsch.c` |
| Level / DIO | Dual-level transition: after the advertised level changes, TX cells for the previous level are kept until 3 DIOs carried the new level and 120 s elapsed (children may miss the unacknowledged multicast DIO). | `ota-sched-tsch.c` |
| MRHOF | Project copy `ota_rpl_mrhof` with the RFC 6719 parent-switch threshold 192 (ETX 1.5, Contiki-NG uses 96) and no ETX punishment on DAO-ACK timeout. The threshold is hard-coded in rpl-classic, so a project-local OF registered via `RPL_CONF_SUPPORTED_OFS` is the only way to change it without touching contiki-ng. | `ota-rpl-mrhof.c`, `project-conf.h` |
| Routes | `RPL_CONF_DEFAULT_LIFETIME 60` (60 x 60 s). | `project-conf.h` |
| TSCH | `TSCH_CONF_MAX_KEEPALIVE_TIMEOUT 20 s`, `TSCH_CONF_DESYNC_THRESHOLD 120 s` kept explicitly (it defaults to 2 x max keep-alive). EB period 4 s during updates via `tsch_set_eb_period()`, restored to `TSCH_EB_PERIOD` at END. | `project-conf.h`, `ota-sched-tsch.c` |
| Orchestra | If `orchestra_parent_knows_us` is set while the Orchestra parent differs from the RPL parent, clear it and send a DAO. Never fired in the runs. | `ota-sched-tsch.c` |
| Kept from v2 | OTA slotframe (len 7, 2 shared TX cells), parent-loss guard, early RX shutdown, uplink watchdog. | |

All stability settings apply only when `OTA_SCHED_TSCH=1`; the Orchestra
baseline build is unchanged.

## test-small.csc (1 BR + 9 nodes, 16 KB)

| Build | Verified | BR ALL DONE | Per-node max | Timeouts |
|---|---|---|---|---|
| v2 | 9/9 | 88.0 s | — | 0 |
| v3 first draft (no dual-level) | 9/9 | 300.0 s | 293.6 s | 54 |
| v3 + dual-level + DAO-ACK | 9/9 | 96.5 s | 90.5 s | 3 |
| v3 final (dual-level, DAO-ACK off) | 9/9 | 104.4 s | 60.9 s | 0 |

The first draft showed why the dual-level transition is needed: node 8
advertised a new level at 334 s, its children 6 and 10 missed that multicast
DIO and listened on the old cells for ~70 s.

## ota-sim.csc (50 nodes, 180 KB)

| Metric | Orchestra baseline | v1 | v2 | v3a (DAO-ACK on) | v3 (final) |
|---|---|---|---|---|---|
| Verified | **49/49** | 33/49 | 36/49 | 22/49 | 26/49 |
| BR ALL DONE | **5585.6 s** | 21600 s (timeout) | 21600 s (timeout) | 21600 s (timeout) | 21600 s (timeout); END never reached any node |
| Per-node OTA time min / median / max (verified) | 523 / 3028 / 5346 s | 175 / 817 / 17204 s | 175 / 855 / 13206 s | 555 / 1111 / 22329 s | 418 / **719** / 2695 s |
| NOTREADY | 5513 | 2116 | 2186 | 1261 | 1285 (nodes with ENERGY only) |
| Duty cycle avg / max | 5.03 / 22.36 % | 11.91 / 19.16 % | 9.41 / 29.24 % | 30.24 / 95.52 % | n/a (no node left update mode) |
| Parentless STATUS lines (whole run) | ~2 % | ~30 % | ~30 % | ~55 % after 1000 s | ~40-44 % |

### Findings

1. **DAO-ACK is harmful under OTA load.** After `RPL_DAO_MAX_RETRANSMISSIONS`
   unacknowledged DAOs, `handle_dao_retransmission()` calls
   `rpl_local_repair()`, which poisons the node and its whole subtree. v3a
   was more stable than v2 for the first 1000 s (parentless 12 % vs 40 %),
   then collapsed to ~55 % parentless as DAO-ACKs were lost. DAO-ACK is
   disabled again in the final v3.
2. **The final v3 is worse than v2** (26 vs 36 verified) and the network
   stays partitioned (~40 % parentless for the whole run), so the BR's END
   announcement reached no node in 3600 s. With several changes applied
   together, the harmful one(s) cannot be identified from these runs:
   candidates are the MRHOF hysteresis 192 (nodes keep a degraded parent
   longer), the 20 s keep-alive (more uplink traffic in the same Orchestra
   cells) and the dual-level TX cells (more OTA TX preemption of Orchestra
   RX).
3. Completed nodes remain fast (median 719 s versus 3028 s for the
   baseline); the data plane is not the bottleneck.

## Recommended next step

A one-factor-at-a-time sweep on top of v2 (each run ~1 h):
v2 + advertised-level latch with dual-level only; v2 + MRHOF 192 only;
v2 + keep-alive 20 s / EB 4 s only. Then combine only the factors that
improve completion.
