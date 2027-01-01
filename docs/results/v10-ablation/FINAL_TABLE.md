# v10 tek tablo (otomatik üretildi: scripts/final_table.py)

Süre = BR ALL DONE, firmware dağıtımının başlangıcından. Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması, yalnız bütün düğümlerin bittiği koşularda. Kanal kayıpları UDGM ile: alım olasılığı 1-(d/50)^2*(1-oran). Eşik 1,5. Aksi yazılmadıkça dağıtım 300 s'de başlıyor. Tam v10 artık Trickle sayfa duyurusu kapalı haliyle; parça kapatma satırları Trickle açık tam v10 üzerinde yapıldı.


## Ana topoloji (49 düğüm, 200 m), kayıpsız, 20 seed

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 18/20 | 3276 | 3734 | 5461 | 136 |
| v8 (mod 1) | 19/20 | 3150 | 3624 | 6969 | 322 |
| v10 mod 0 | 20/20 | 3335 | 3430 | 4301 | 188 |
| tam v10 (mod 2, Trickle kapalı) | 20/20 | 3154 | 3208 | 4193 | 184 |
| Trickle açık tam v10 (eski) | 20/20 | 3143 | 3219 | 4207 | 179 |
| Trickle açık, RX penceresi kapalı | 20/20 | 2977 | 3136 | 4087 | 188 |
| Trickle açık, geçiş kapalı | 20/20 | 3100 | 3249 | 3569 | 179 |
| Trickle açık, ek ortak hücre kapalı | 17/20 | 3601 | 4091 | 7285 | 137 |

## Ana topoloji, kayıplı 0,8, 20 seed

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 12/20 | 5698 | 6694 | 11047 | 237 |
| v8 (mod 1) | 18/20 | 3875 | 5146 | 10161 | 431 |
| v10 mod 0 | 20/20 | 4502 | 4603 | 5791 | 256 |
| tam v10 (mod 2, Trickle kapalı) | 20/20 | 3656 | 3618 | 4369 | 273 |
| Trickle açık tam v10 (eski) | 20/20 | 3739 | 3710 | 4447 | 259 |
| Trickle açık, RX penceresi kapalı | 20/20 | 3652 | 3770 | 4524 | 310 |
| Trickle açık, geçiş kapalı | 20/20 | 4403 | 4497 | 5490 | 235 |
| Trickle açık, ek ortak hücre kapalı | 9/20 | 4794 | 5295 | 7563 | 264 |

## Ana topoloji, kayıplı 0,6, 10 seed

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 0/10 | - | - | - | - |
| v8 (mod 1) | 3/10 | 11047 | 10424 | 11129 | 921 |
| v10 mod 0 | 10/10 | 5851 | 6192 | 8471 | 325 |
| tam v10 (mod 2, Trickle kapalı) | 10/10 | 4732 | 5032 | 6372 | 398 |
| Trickle açık tam v10 (eski) | 10/10 | 4804 | 5115 | 6607 | 371 |
| Trickle açık, RX penceresi kapalı | 10/10 | 4901 | 4899 | 5878 | 426 |
| Trickle açık, geçiş kapalı | 10/10 | 5890 | 6147 | 7892 | 304 |
| Trickle açık, ek ortak hücre kapalı | 0/10 | - | - | - | - |

## Ana topoloji, 0,8: dağıtım 1500 s'de (ağ kurulduktan sonra) başlayınca, 300 s'de takılan seed'ler

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 8/8 | 4952 | 5107 | 7193 | 185 |
| v8 | 2/2 | 4033 | 4033 | 4163 | 477 |
| tam, ek ortak hücre kapalı | 8/11 | 4045 | 4069 | 5405 | 210 |

## Ana topoloji, 0,6: dağıtım 3000 s'de (ağ kurulduktan sonra) başlayınca, 300 s'de takılan seed'ler; sınır 17100 s

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 2/10 | 8520 | 8520 | 10709 | 311 |
| v8 | 6/7 | 5730 | 6037 | 7615 | 638 |
| tam, ek ortak hücre kapalı | 3/10 | 5946 | 6797 | 9330 | 321 |

## Tam v10, ek ortak hücre kapalı, vazgeçme sonrası 4 pencere bekleme, 0,8

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| 300 s başlangıç, 20 seed | 10/20 | 4862 | 5867 | 10622 | 249 |
| 1500 s başlangıç, beklemesizde takılan 3 seed | 3/3 | 7224 | 7810 | 12792 | 203 |

## Geçiş eşiği, ana topoloji, 0,8, 20 seed (Trickle açık tam v10 üzerinde)

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| eşik 1,3 | 20/20 | 3835 | 3812 | 4363 | 312 |
| eşik 1,5 (Trickle açık) | 20/20 | 3739 | 3710 | 4447 | 259 |
| eşik 2,0 | 20/20 | 4172 | 4248 | 5388 | 234 |
| eşik 2,5 | 20/20 | 4393 | 4544 | 5860 | 247 |

## Topoloji sık: 49 düğüm, 140 m, ortalama 14 komşu, en çok 3 sekme; 0,8, seed 1-10


### dağıtım 300 s'de

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 0/10 | - | - | - | - |
| v8 (mod 1) | 1/10 | 9237 | 9237 | 9237 | 630 |
| v10 mod 0 | 10/10 | 5727 | 6920 | 12061 | 278 |
| tam v10 (mod 2, Trickle kapalı) | 10/10 | 5940 | 7045 | 11744 | 314 |
| Trickle açık tam v10 (eski) | 10/10 | 6470 | 6978 | 11790 | 297 |

### dağıtım 6000 s'de (ağ kurulduktan sonra; süre sınırı aynı oranda uzun)

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 3/10 | 6408 | 6149 | 6751 | 209 |
| v8 (mod 1) | 5/10 | 7865 | 7462 | 9569 | 547 |
| v10 mod 0 | 10/10 | 5228 | 5671 | 9158 | 311 |
| tam v10 (mod 2, Trickle kapalı) | 10/10 | 4578 | 4734 | 6124 | 315 |

## Topoloji seyrek: 49 düğüm, 280 m, ortalama 4 komşu, en çok 7 sekme; 0,8, seed 1-10


### dağıtım 300 s'de

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 10/10 | 4017 | 4274 | 6446 | 167 |
| v8 (mod 1) | 10/10 | 3138 | 3185 | 3515 | 328 |
| v10 mod 0 | 10/10 | 3951 | 3927 | 4343 | 249 |
| tam v10 (mod 2, Trickle kapalı) | 10/10 | 3072 | 3224 | 4001 | 225 |
| Trickle açık tam v10 (eski) | 10/10 | 3153 | 3158 | 3809 | 229 |

### dağıtım 1500 s'de (ağ kurulduktan sonra; süre sınırı aynı oranda uzun)

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 10/10 | 4606 | 4487 | 5461 | 188 |
| v8 (mod 1) | 10/10 | 3246 | 3282 | 3821 | 399 |
| v10 mod 0 | 10/10 | 4094 | 4067 | 4990 | 258 |
| tam v10 (mod 2, Trickle kapalı) | 10/10 | 3430 | 3448 | 3859 | 267 |

## Topoloji büyük: 99 düğüm, 280 m, ortalama 8 komşu, en çok 8 sekme, sınır 21600 s; 0,8, seed 1-10


### dağıtım 300 s'de

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 0/10 | - | - | - | - |
| v8 (mod 1) | 2/10 | 14038 | 14038 | 19580 | 862 |
| v10 mod 0 | 10/10 | 6112 | 5847 | 7030 | 359 |
| tam v10 (mod 2, Trickle kapalı) | 10/10 | 4877 | 4869 | 5871 | 313 |
| Trickle açık tam v10 (eski) | 10/10 | 5202 | 5019 | 5726 | 298 |

### dağıtım 3000 s'de (ağ kurulduktan sonra; süre sınırı aynı oranda uzun)

| kol | hepsi bitti | medyan süre (s) | ortalama (s) | %90 (s) | medyan radyo (s) |
|---|---|---|---|---|---|
| Orchestra | 6/10 | 8396 | 10129 | 19030 | 280 |
| v8 (mod 1) | 8/10 | 11280 | 10506 | 18791 | 745 |
| v10 mod 0 | 10/10 | 4989 | 5366 | 7033 | 299 |
| tam v10 (mod 2, Trickle kapalı) | 10/10 | 4423 | 4543 | 6393 | 330 |
