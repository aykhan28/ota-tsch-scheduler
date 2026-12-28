# v10 adım 1 kontrolü: mod bayrağı + varsayılan ek ortak hücre (28 Ara 2026)

Kurulum: yerel dal v10 (main b20bdcf üstü), ota-sim, OTA_SCHED_TSCH=0 OTA_SCHED_V10=1, Contiki-NG 735e87c, Cooja fabff3e, OpenJDK 25, kayıpsız UDGM, 14400 s sınırı, ALL DONE'dan 1800 s sonra dur kuralı (addc11 ile aynı). Betik: scripts/run_v10.sh. Çıktılar: runs/check/.

| koşu | ALL DONE (v10) | ALL DONE (gece addc11) | 49/49 | log (OTA-SCHED satırları hariç) | nodes.csv |
|---|---|---|---|---|---|
| seed 4, mod 0 | 3863402 ms | 3863402 ms | evet | birebir aynı | aynı |
| seed 14, mod 0 | 3348832 ms | 3348832 ms | evet | son "Test ended" satırı hariç aynı | aynı |
| seed 19, mod 0 | 2963442 ms | 2963442 ms | evet | son "Test ended" satırı hariç aynı | aynı |
| seed 4, BR mod 1 duyuruyor | 3863402 ms | 3863402 ms | evet | birebir aynı | - |

- OTA-SCHED satırları yalnız metin olarak farklı (addcommon yerine v10); zamanları ve düğümleri aynı.
- Seed 14 ve 19'da yalnız Cooja'nın en son "Test ended at simulation time" satırı 46 ms / 31 µs kadar farklı; bütün END satırlarından sonra geliyor, hiçbir ölçümü etkilemiyor. Sebebine bakılmadı.
- Mod 1 koşusu: 50 düğümün hepsi "announced 1" yazdı ve uyarıyla mod 0'a döndü (mod 1 henüz yok). Bayrak bütün ağa ulaşıyor. Sonucun mod 0 ile aynı olması beklenen: mesaj boyu değişmediği için zamanlama değişmiyor.
- Ne gösteriyor: v10 mod 0, gecenin ek ortak hücre koluyla bu üç seed'de aynı sonucu veriyor; bayrak eklemek davranışı değiştirmedi. Ne göstermiyor: kayıplı kanal, mod 1/2, diğer 17 seed (aynı kod yolu, koşulmadı).
