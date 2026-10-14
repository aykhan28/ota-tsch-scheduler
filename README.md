# OTA-Schedular

WSN'de border router'a (BR) yeni firmware geldiğinde güncellemenin tüm ağa yayılması,
düğümlerin güncelleme süresince OTA scheduler'ına geçmesi ve transfer bitince normal
konfigürasyona dönmesi (görev tanımı: [`todo.md`](todo.md)).

## 1. Aşama — Cooja simülasyonu (`ota-sim/`)

1 BR + 49 rastgele düğüm, Energest açık, 180 KB imaj: güncelleme etiketi (Trickle duyuru),
RPL ağacı üzerinde sayfa bazlı pipeline transfer, CRC16/CRC32 + XOR parity bütünlük
kontrolü, END ile normale dönüş. TSCH scheduler'ı ayrı yazılacak; arayüz
`ota-sim/ota-sched.h` (`ota_sched_update_begin/end`).

Ayrıntılar, önerilen RPL/TSCH konfigürasyonları ve sonuçlar: [`ota-sim/README.md`](ota-sim/README.md).

```bash
git clone https://github.com/Omu-Ceng-Research/OTA-Schedular.git
cd OTA-Schedular
git submodule update --init                              # contiki-ng
git -C contiki-ng submodule update --init tools/cooja    # yalnızca Cooja gerekli
cd ota-sim && make TARGET=cooja
```

`contiki-ng/` alt modülü, simülasyonun test edildiği Contiki-NG sürümüne sabitlenmiştir.
`--recursive` kullanmayın: contiki-ng'nin tüm alt modülleri (nRF/TI SDK'ları vb.)
çok büyüktür ve simülasyon için gerekmez.
