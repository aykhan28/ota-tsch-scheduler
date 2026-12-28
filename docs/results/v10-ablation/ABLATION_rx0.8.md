# v10 ablasyonu, kayıplı kanal success_ratio_rx 0.8 (abl08)

Kurulum: Cooja, 50 düğüm, 180 KB, RPL classic varsayılan, UDGM 50/100 m, alım olasılığı 1-(d/50)^2*(1-oran). Süre = BR ALL DONE (firmware başlangıcından). Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması, yalnız 49/49 biten koşularda. Oranlar yalnız v8 ile ikisinin de bittiği seed'lerde, seed seed eşlenerek.

| kol | koşu | 49/49 | medyan süre | ortalama | %90 | medyan radyo | süre / v8 (medyan) | radyo / v8 (medyan değişim) | geçen bağlantı (ort.) | HAVE gönderilen / kullanılan (ort.) |
|---|---|---|---|---|---|---|---|---|---|---|
| Orchestra, yedek kapalı | 20 | 12 | 5698 s | 6694 s | 11047 s | 237 s | 1.40 | -52 % | 0.0 | - |
| v8 (v10 mod 1) | 20 | 18 | 3875 s | 5146 s | 10161 s | 431 s | - | - | 0.0 | - |
| v10 mod 0 (yalnız ek ortak hücre) | 20 | 20 | 4502 s | 4603 s | 5791 s | 256 s | 1.11 | -35 % | 0.0 | - |
| v10 tam (mod 2 + RX penceresi + Trickle) | 20 | 20 | 3739 s | 3710 s | 4447 s | 259 s | 0.89 | -41 % | 36.6 | 8549 / 3169 |
| tam, Trickle duyurusu kapalı | 20 | 20 | 3656 s | 3618 s | 4369 s | 273 s | 0.86 | -37 % | 39.8 | - |
| tam, RX penceresi kapalı | 20 | 20 | 3652 s | 3770 s | 4524 s | 310 s | 0.92 | -26 % | 39.5 | 8287 / 2968 |
| tam, geçiş kapalı | 20 | 20 | 4403 s | 4497 s | 5489 s | 235 s | 1.01 | -40 % | 0.0 | 8686 / 3372 |
| tam, ek ortak hücre kapalı | 20 | 9 | 4794 s | 5295 s | 7563 s | 264 s | 1.37 | -38 % | 26.6 | 2904 / 703 |

Seed başına ALL DONE (s; "-" = 49/49 bitmedi, boş = koşulmadı):

| seed | base | v8 | m0 | full | full-have | full-rxw | full-switch | full-extra |
|---|---|---|---|---|---|---|---|---|
| 1 | 5812 | 4597 | 5450 | 4214 | 4369 | 4603 | 5208 | 4794 |
| 2 | 4357 | 3791 | 4312 | 3951 | 2976 | 3518 | 4030 | - (35/49) |
| 3 | - (33/49) | - (46/49) | 4412 | 3102 | 2791 | 3532 | 4442 | - (44/49) |
| 4 | - (42/49) | 3054 | 4077 | 3599 | 3837 | 3446 | 3924 | 3463 |
| 5 | 11047 | 3776 | 4739 | 3920 | 3683 | 3589 | 3692 | - (35/49) |
| 6 | - (39/49) | 5826 | 3787 | 3284 | 3416 | 3424 | 3744 | - (37/49) |
| 7 | 4613 | 3278 | 4819 | 4447 | 3381 | 4050 | 4047 | 4500 |
| 8 | 5250 | 5162 | 4492 | 4100 | 3825 | 3946 | 4364 | 7563 |
| 9 | - (31/49) | - (46/49) | 3666 | 3619 | 3035 | 3298 | 4993 | - (37/49) |
| 10 | - (30/49) | 8989 | 3993 | 3796 | 3628 | 3627 | 3928 | - (30/49) |
| 11 | 4637 | 3347 | 3605 | 3667 | 2843 | 3046 | 3457 | - (48/49) |
| 12 | 4365 | 3744 | 3425 | 2589 | 2913 | 3028 | 3631 | 4036 |
| 13 | - (33/49) | 7067 | 6151 | 3800 | 4157 | 3307 | 5379 | - (31/49) |
| 14 | 11534 | 3379 | 5791 | 3683 | 3233 | 4122 | 5093 | - (44/49) |
| 15 | 6720 | 3849 | 5426 | 3925 | 3839 | 4503 | 5832 | 5357 |
| 16 | - (35/49) | 10161 | 4815 | 4513 | 4431 | 4524 | 4691 | - (37/49) |
| 17 | 5584 | 3901 | 4891 | 3405 | 3407 | 3677 | 5209 | 4143 |
| 18 | 6595 | 10454 | 5431 | 3811 | 4246 | 4300 | 5489 | - (46/49) |
| 19 | - (39/49) | 3664 | 4513 | 3459 | 4349 | 3975 | 4306 | 7337 |
| 20 | 9806 | 4587 | 4257 | 3307 | 3995 | 3894 | 4483 | 6458 |

## Seed seed karşılaştırma (aynı seed'de ikisi de 49/49 bitirdiyse; kazanılan / kaybedilen seed sayısı)
| karşılaştırma | daha hızlı | daha az radyo |
|---|---|---|
| tam v10 / v8 | 11 / 7 | 18 / 0 |
| tam v10 / mod 0 | 19 / 1 | 8 / 12 |
| tam v10 / Trickle kapalı | 9 / 11 | 12 / 8 |
| tam v10 / RX penceresi kapalı | 11 / 9 | 19 / 1 |
| tam v10 / geçiş kapalı | 17 / 3 | 6 / 14 |
| Trickle kapalı tam / v8 | 15 / 3 | 18 / 0 |

## Ne gösteriyor (ölçülen, tek topoloji, UDGM kayıp modeli, eşikler ayarlanmadı)
- Tamamlama: ek ortak hücreli bütün v10 kolları 20/20; v8 18/20, Orchestra 12/20, ek hücresiz kol 9/20.
- Ek ortak hücre şart: o kapatılınca kol Orchestra'dan da kötü (9/20). Sebebi incelenmedi (ETX düzeltmesinden sonra da böyle).
- Geçiş hızı getiriyor: tam v10, geçişi kapalı haline göre 20 seed'in 17'sinde daha hızlı (medyan 3739 s'ye 4403 s), bedeli biraz radyo.
- RX penceresi radyo kazandırıyor: kapatınca medyan radyo 259 s'den 310 s'ye çıkıyor, hız değişmiyor.
- Trickle sayfa duyurusu bu kanalda işe yaramıyor: kapalıyken hız biraz daha iyi (medyan 3656 s), radyo biraz daha fazla (273 s'ye 259 s); seed seed fark iki yönde de var.
- v8'e göre tam v10: 18 seed'in hepsinde daha az radyo (medyan -%41), hız benzer (medyan oran 0,89; 11'e 7), kuyruk çok daha iyi (%90'lık dilim 4447 s'ye 10161 s).
