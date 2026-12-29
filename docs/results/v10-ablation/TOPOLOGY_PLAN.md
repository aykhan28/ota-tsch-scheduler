# v10, 4. adım: başka topolojiler (plan, henüz koşulmadı)

Aykhan'ın onayladığı sıra (28 Ara 21:13): "v10, mod 0, v8 ve Orchestra'yı 2-3 farklı topolojide, farklı büyüklük ve yoğunlukta denemek." Topoloji seçimi, kanal ve seed sayısı benim önerim.

## Topolojiler
Hepsi repodaki `ota-sim/gen-csc.py` ile üretiliyor (yerleşim tohumu 1, BR ortada, 50 m menzil, 100 m girişim). Bu betik varsayılan ayarlarla şimdiki `ota-sim.csc`'yi birebir üretiyor (diff boş), yani aynı üreteçle yalnız alan ve düğüm sayısı değişiyor.

| ad | düğüm | alan | ortalama komşu | en uzak sekme | ortalama sekme | zaman sınırı |
|---|---|---|---|---|---|---|
| şimdiki | 49 | 200 m | 7,4 | 5 | 2,57 | 14400 s |
| dense | 49 | 140 m | 14,4 | 3 | 1,55 | 14400 s |
| sparse | 49 | 280 m | 4,4 | 7 | 3,27 | 14400 s |
| large | 99 | 280 m | 8,3 | 8 | 3,38 | 21600 s |

large, şimdiki ağla aynı yoğunlukta ama iki kat büyük; zaman sınırını bu yüzden 6 saate çıkardım.

## Kollar, kanal, seed (önerim)
- Kollar: tam v10 (mod 2), mod 0, v8 (mod 1), Orchestra (base).
- Kanal: kayıplı 0,8 (farkların göründüğü yer). Zaman kalırsa kayıpsız da.
- Seed: 1-10 (Cooja rastgele tohumu). 3 topoloji × 4 kol × 10 seed = 120 koşu. large koşuları en pahalısı.
- Geçiş eşiği taraması bitince tam v10 seçilen eşikle koşulmalı; tarama bitmeden başlarsa eşik 1,5 kalır ve bu raporda yazılır.

## Nasıl koşulur
`scripts/run_topo.sh ARM SEED RXR TAG TOPO` (run_arm.sh ile aynı kollar; kod değişmiyor, yalnız csc yeniden üretiliyor), kuyruk için `scripts/queue_topo.sh QUEUE N`, satır biçimi `ARM SEED 0.8 topo TOPO`. Sonuçlar `runs/topo/TOPO_ARM_sS_rx0.8` altına düşer.
