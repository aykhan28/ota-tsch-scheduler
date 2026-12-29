# Geçiş eşiği taraması, kayıplı 0,8 kanal, 20 seed

Eşik: 32 OTA DATA çerçevelik pencerede çerçeve başına ortalama MAC gönderim sayısı bu değeri aşınca bağlantı özel hücreye geçer. Diğer her şey tam v10 (RX penceresi + Trickle duyurusu açık). 1,5 koşuları ablasyondaki "full" kolu; 1,3 / 2,0 / 2,5 dört paralel görevde koşuldu (run_arm2.sh). Süre = BR ALL DONE; radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması. Geçiş: "satır" = günlükteki "now dedicated" satırı, "bağlantı" = farklı ebeveyn-çocuk çifti, "çocuk" = geçişi olan farklı düğüm.

| eşik | 49/49 | medyan süre | ortalama | %90 | medyan radyo | geçiş satır / bağlantı / çocuk (ort.) | süre/v8 (medyan) | daha hızlı/yavaş (v8) | radyo/v8 (medyan) | süre/mod 0 (medyan) | daha hızlı/yavaş (mod 0) | radyo/mod 0 (medyan) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1,3 | 20/20 | 3835 s | 3812 s | 4363 s | 312 s | 59.2 / 59.2 / 42.8 | 0.92 | 14/4 | -27 % | 0.84 | 18/2 | +17 % |
| 1,5 | 20/20 | 3739 s | 3710 s | 4447 s | 259 s | 36.6 / 36.6 / 29.1 | 0.89 | 11/7 | -41 % | 0.80 | 19/1 | +3 % |
| 2,0 | 20/20 | 4172 s | 4248 s | 5388 s | 234 s | 8.3 / 8.3 / 8.1 | 0.97 | 10/8 | -46 % | 0.96 | 11/9 | -9 % |
| 2,5 | 20/20 | 4393 s | 4544 s | 5860 s | 247 s | 2.0 / 2.0 / 1.9 | 1.10 | 8/10 | -40 % | 0.99 | 14/6 | -7 % |
| mod 0 (geçiş yok) | 20/20 | 4502 s | 4603 s | 5791 s | 256 s | - | 1.11 | 8/10 | -35 % | - | - | - |
| v8 | 18/20 | 3875 s | 5146 s | 10161 s | 431 s | - | - | - | - | - | - | - |

Seed başına ALL DONE (s) ve geçen bağlantı sayısı:

| seed | 1,3 | 1,5 | 2,0 | 2,5 | mod 0 (geçiş yok) | v8 |
|---|---|---|---|---|---|---|
| 1 | 4344 (62) | 4214 (32) | 4406 (9) | 4856 (1) | 5450 | 4597 |
| 2 | 3445 (68) | 3951 (37) | 4025 (9) | 4303 (3) | 4312 | 3791 |
| 3 | 3335 (74) | 3102 (43) | 3615 (6) | 3752 (4) | 4412 | - (46/49) |
| 4 | 4168 (58) | 3599 (31) | 4345 (6) | 3913 (1) | 4077 | 3054 |
| 5 | 3057 (64) | 3920 (42) | 3333 (13) | 3555 (1) | 4739 | 3776 |
| 6 | 4468 (47) | 3284 (36) | 4094 (7) | 3677 (2) | 3787 | 5826 |
| 7 | 4072 (53) | 4447 (42) | 3373 (7) | 4536 (1) | 4819 | 3278 |
| 8 | 4275 (59) | 4100 (43) | 4089 (7) | 5860 (1) | 4492 | 5162 |
| 9 | 3061 (56) | 3619 (27) | 3958 (13) | 3851 (2) | 3666 | - (46/49) |
| 10 | 3415 (58) | 3796 (37) | 4481 (5) | 3661 (2) | 3993 | 8989 |
| 11 | 3200 (52) | 3667 (35) | 3722 (6) | 3984 (0) | 3605 | 3347 |
| 12 | 3306 (54) | 2589 (41) | 3580 (7) | 3381 (4) | 3425 | 3744 |
| 13 | 4138 (51) | 3800 (35) | 4609 (6) | 5569 (5) | 6151 | 7067 |
| 14 | 3879 (60) | 3683 (38) | 4161 (12) | 6030 (1) | 5791 | 3379 |
| 15 | 3634 (63) | 3925 (31) | 5388 (11) | 5790 (4) | 5426 | 3849 |
| 16 | 4306 (78) | 4513 (42) | 4184 (14) | 4584 (3) | 4815 | 10161 |
| 17 | 3742 (60) | 3405 (33) | 6094 (7) | 5538 (1) | 4891 | 3901 |
| 18 | 4363 (51) | 3811 (32) | 4422 (6) | 5344 (0) | 5431 | 10454 |
| 19 | 3791 (63) | 3459 (42) | 4586 (8) | 4483 (1) | 4513 | 3664 |
| 20 | 4238 (54) | 3307 (34) | 4486 (8) | 4222 (3) | 4257 | 4587 |

Seed eşlemeli, 1,5 ile karşılaştırma (daha hızlı / daha yavaş seed sayısı, 1,5 açısından):

- 1,5 / 1,3: 12 seed daha hızlı, 8 seed daha yavaş
- 1,5 / 2,0: 16 seed daha hızlı, 4 seed daha yavaş
- 1,5 / 2,5: 18 seed daha hızlı, 2 seed daha yavaş

## Ne gösteriyor
- Dört eşik de 20/20 bitirdi.
- 1,5 en dengeli: medyan ve ortalama süre en kısa, radyosu mod 0'a yakın (+%3), v8'den %41 az. 2,0 ve 2,5'e göre seed'lerin çoğunda daha hızlı (16/20, 18/20); 1,3'e göre fark küçük ve iki yönlü (12/8), ama 1,3 daha fazla radyo harcıyor (mod 0'a göre +%17).
- Eşik büyüdükçe geçiş azalıyor (ortalama 59 → 37 → 8 → 2 bağlantı) ve sonuç mod 0'a yaklaşıyor; 2,5'te neredeyse mod 0.
- Geçişler tek yönlü olduğu için günlük satırı sayısı farklı ebeveyn-çocuk çifti sayısıyla birebir aynı çıktı (tekrar geçiş yok). Bağlantı sayısı 49'u aşabiliyor, çünkü çocuklar koşu sırasında ebeveyn değiştiriyor; geçişi olan farklı çocuk sayısı 1,3'te ortalama 43.
- Yalnız 0,8 kanal ve tek topoloji. Kayıpsız ve 0,6 kanalda bu tarama yapılmadı; 1,5 orada da varsayılan.
