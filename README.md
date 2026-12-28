# OTA-Schedular

WSN'de border router'a (BR) yeni firmware geldiğinde güncellemenin tüm ağa yayılması,
düğümlerin güncelleme süresince OTA scheduler'ına geçmesi ve transfer bitince normal
konfigürasyona dönmesi.

## 1. Aşama — Cooja simülasyonu (`ota-sim/`)

1 BR + 49 rastgele düğüm, Energest açık, 180 KB imaj: güncelleme etiketi (Trickle duyuru),
RPL ağacı üzerinde sayfa bazlı pipeline transfer, CRC16/CRC32 + XOR parity bütünlük
kontrolü, END ile normale dönüş. TSCH scheduler'ı ayrı yazılacak; arayüz
`ota-sim/ota-sched.h` (`ota_sched_update_begin/end`).

Ayrıntılar, önerilen RPL/TSCH konfigürasyonları ve sonuçlar: [`ota-sim/README.md`](ota-sim/README.md).

```bash
git clone https://github.com/aykhan28/ota-tsch-scheduler.git
cd ota-tsch-scheduler
git submodule update --init                              # contiki-ng
git -C contiki-ng submodule update --init tools/cooja    # yalnızca Cooja gerekli
cd ota-sim && make TARGET=cooja
```

`contiki-ng/` alt modülü, simülasyonun test edildiği Contiki-NG sürümüne sabitlenmiştir.
`--recursive` kullanmayın: contiki-ng'nin tüm alt modülleri (nRF/TI SDK'ları vb.)
çok büyüktür ve simülasyon için gerekmez.

## OTA-aware TSCH scheduler (English)

`ota-sim/ota-sched-tsch.c` implements the `ota-sched.h` hooks: an
Orchestra-aligned OTA slotframe that is installed only during an update.
It uses Orchestra-orthogonal channel offsets, never preempts Orchestra RX
cells, and confines OTA traffic to RPL tree edges.

```bash
make -C ota-sim TARGET=cooja                    # OTA-TSCH scheduler (OTA_SCHED_TSCH=1, default)
make -C ota-sim TARGET=cooja OTA_SCHED_TSCH=0   # stock Orchestra baseline (weak hooks only)
```

Run the 50-node / 180 KB benchmark headless and analyse it:

```bash
contiki-ng/tools/cooja/gradlew -p contiki-ng/tools/cooja run \
  --args="--no-gui --contiki=$PWD/contiki-ng --logdir=$PWD/out $PWD/ota-sim/ota-sim.csc"
python3 ota-sim/analyze.py out/COOJA.testlog
```

Cooja builds the firmware itself from the `<commands>` make line of the
`.csc` file. To benchmark the baseline in Cooja, add `OTA_SCHED_TSCH=0` to
that line. `scripts/summarize_multiseed.py` aggregates several seeds.

Results, root causes and design: [`docs/FINAL_BENCHMARK_REPORT.md`](docs/FINAL_BENCHMARK_REPORT.md).
Five seeds, 50 nodes, 180 KB:
- the OTA-TSCH scheduler verified 49/49 in all five runs;
- the stock Orchestra schedule completed only three of them, stalling at
  39/49 and 13/49 in the other two;
- on the seeds both completed, OTA-TSCH was 2.0–2.5x faster with 15 % less
  total radio-on time. The baseline's OTA client can fall back to non-parent
  sources, while the OTA-TSCH client requests only from its RPL parent, so
  this figure is not the effect of the scheduler alone.

Fifteen further seeds (6–20, report section 7): OTA-TSCH completed 14 of
15, the stock schedule 2 of 15. Over seeds 1–20 that is 19/20 against
5/20. Seed 19 stalls at 34/49 through an RPL rank-increase lockout that
also hits the baseline; with that RPL limit off, v8 completes it.

With the RPL rank-increase limit off (report section 8), OTA-TSCH completes
20/20 seeds and the stock schedule 3/20. A full-log rerun shows the stock
schedule's parent loss comes from unicast frames to non-parent, non-child
neighbours, mostly the OTA client's fallback source.

Fair-client check (report section 9): with the baseline OTA client also
restricted to its RPL parent (`-DOTA_DEFAULT_CONF_ALT_SOURCE=0`), the stock
schedule completes 18/20 seeds against 20/20 for OTA-TSCH, at about the
same median speed and about half the radio-on time.

With the default RPL configuration (report section 10), the fair-client
baseline completes 18/20 seeds against 19/20 for OTA-TSCH; OTA-TSCH is
1.18x faster at the median and uses about twice the radio-on time.
