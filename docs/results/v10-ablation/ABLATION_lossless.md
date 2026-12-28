# v10 ablasyonu, kayıplı kanal success_ratio_rx 1.0 (ll)

Kurulum: Cooja, 50 düğüm, 180 KB, RPL classic varsayılan, UDGM 50/100 m, alım olasılığı 1-(d/50)^2*(1-oran). Süre = BR ALL DONE (firmware başlangıcından). Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması, yalnız 49/49 biten koşularda. Oranlar yalnız v8 ile ikisinin de bittiği seed'lerde, seed seed eşlenerek.

| kol | koşu | 49/49 | medyan süre | ortalama | %90 | medyan radyo | süre / v8 (medyan) | radyo / v8 (medyan değişim) | geçen bağlantı (ort.) | HAVE gönderilen / kullanılan (ort.) |
|---|---|---|---|---|---|---|---|---|---|---|
| Orchestra, yedek kapalı | 20 | 18 | 3276 s | 3734 s | 5461 s | 136 s | 1.18 | -56 % | 0.0 | - |
| v8 (v10 mod 1) | 20 | 19 | 3150 s | 3624 s | 6969 s | 322 s | - | - | 0.0 | - |
| v10 mod 0 (yalnız ek ortak hücre) | 20 | 20 | 3335 s | 3430 s | 4301 s | 188 s | 1.20 | -40 % | 0.0 | - |
| v10 tam (mod 2 + RX penceresi + Trickle) | 20 | 20 | 3143 s | 3219 s | 4207 s | 179 s | 1.06 | -43 % | 4.8 | 7572 / 2864 |
| tam, Trickle duyurusu kapalı | 20 | 20 | 3154 s | 3208 s | 4193 s | 184 s | 1.07 | -41 % | 4.8 | - |
| tam, RX penceresi kapalı | 20 | 20 | 2977 s | 3136 s | 4087 s | 188 s | 0.98 | -40 % | 5.0 | 7521 / 2880 |
| tam, geçiş kapalı | 20 | 20 | 3100 s | 3249 s | 3569 s | 179 s | 1.06 | -40 % | 0.0 | 7966 / 3062 |
| tam, ek ortak hücre kapalı | 20 | 17 | 3601 s | 4091 s | 7285 s | 137 s | 1.16 | -56 % | 5.0 | 6141 / 1794 |

Seed başına ALL DONE (s; "-" = 49/49 bitmedi, boş = koşulmadı):

| seed | base | v8 | m0 | full | full-have | full-rxw | full-switch | full-extra |
|---|---|---|---|---|---|---|---|---|
| 1 | 3596 | 2787 | 3783 | 4207 | 2673 | 4324 | 3412 | 3786 |
| 2 | 2705 | 4316 | 3594 | 3256 | 3209 | 2626 | 2549 | - (40/49) |
| 3 | 2118 | 3518 | 2858 | 2791 | 2358 | 2800 | 2750 | 2931 |
| 4 | - (34/49) | 3150 | 3863 | 3636 | 3640 | 2782 | 3115 | - (40/49) |
| 5 | 9688 | 7943 | 2559 | 2427 | 2667 | 2972 | 3559 | 8797 |
| 6 | 5461 | 3473 | 4751 | 4401 | 4647 | 4087 | 5427 | 3778 |
| 7 | 3052 | 6969 | 3224 | 3143 | 3662 | 2981 | 3078 | 4567 |
| 8 | 2974 | 3736 | 4301 | 2923 | 3103 | 3243 | 3295 | 7285 |
| 9 | 3296 | 2791 | 3372 | 3142 | 2933 | 2956 | 2999 | 2908 |
| 10 | 3395 | 2826 | 3380 | 3737 | 4193 | 3724 | 3443 | 3601 |
| 11 | 3115 | 2668 | 3305 | 2832 | 3051 | 2911 | 3031 | 3313 |
| 12 | 3526 | 3737 | 2848 | 2677 | 2959 | 2680 | 2785 | 2815 |
| 13 | 3034 | 2331 | 3322 | 3138 | 3294 | 2687 | 2831 | 2895 |
| 14 | - (31/49) | 4890 | 3349 | 3653 | 2756 | 3372 | 3024 | 5493 |
| 15 | 3612 | 2307 | 2840 | 3279 | 3421 | 3130 | 3569 | 3849 |
| 16 | 3569 | 2613 | 4299 | 3551 | 3416 | 3542 | 3474 | 3193 |
| 17 | 2980 | 2995 | 3241 | 3184 | 3205 | 2949 | 3167 | 3237 |
| 18 | 3256 | 3354 | 3433 | 2808 | 3737 | 3076 | 3085 | 4232 |
| 19 | 4866 | - (34/49) | 2963 | 2727 | 2527 | 3003 | 3024 | - (43/49) |
| 20 | 2976 | 2458 | 3311 | 2859 | 2714 | 2882 | 3361 | 2861 |

Not: base, v8 ve m0 sütunları 27 Ara gece koşularından (aynı kurulum). v10 mod 0 ve mod 1, seed 4'te (mod 0 ayrıca 14 ve 19'da) gece sonuçlarını birebir verdi; v10 dalından derlenen Orchestra seed 14'te gece sonucuyla birebir (nodes.csv aynı). Yeni kollar runs/ll (4 paralel görev, her makinede kontrol koşusu m0 seed 4 = 3863402 ms).

## Seed seed karşılaştırma (kazanılan / kaybedilen seed)
| karşılaştırma | daha hızlı | daha az radyo |
|---|---|---|
| tam v10 / v8 | 8 / 11 | 19 / 0 |
| tam v10 / mod 0 | 16 / 4 | 15 / 5 |
| tam v10 / Trickle kapalı | 12 / 8 | 12 / 8 |
| tam v10 / RX penceresi kapalı | 9 / 11 | 12 / 8 |
| tam v10 / geçiş kapalı | 9 / 11 | 12 / 8 |
| mod 0 / v8 | 6 / 13 | 19 / 0 |

## Ne gösteriyor (kayıpsız kanal)
- Kayıpsızda geçiş az tetikleniyor (ortalama ~5 bağlantı), bu yüzden ek hücreli bütün v10 kolları birbirine yakın; parçalar arasındaki farklar seed seed iki yönlü.
- Tam v10 20/20, v8 19/20; hız v8 ile aynı düzeyde (medyan 3143 s'ye 3150 s; 8'e 11 seed), radyo 19 seed'in hepsinde daha az (medyan -%43).
- Tam v10 mod 0'dan çoğu seed'de hızlı (16'ya 4), radyosu da çoğunlukla az (15'e 5).
- Ek ortak hücre kapalı kol 17/20 (Orchestra 18/20); kayıpsızda da tamamlamayı ek hücre sağlıyor.
