# Trickle kapalı tam v10, seed eşlemeli karşılaştırma (otomatik: scripts/paired2.py)

Yalnız iki kolun da bütün düğümleri bitirdiği seed'ler sayılır. "a / b" = tam v10'un daha iyi / daha kötü olduğu seed sayısı. Radyo azalması = iki kolun medyan radyosu arasındaki fark, aynı seed'lerde.


## tam v10 (Trickle kapalı) / v8

| küme | ortak biten seed | daha hızlı | daha az radyo | medyan radyo azalması |
|---|---|---|---|---|
| kayıpsız, 20 seed | 19 | 8 / 11 | 19 / 0 | 43 % |
| 0,8, 20 seed | 18 | 15 / 3 | 18 / 0 | 36 % |
| 0,6, 10 seed | 3 | 3 / 0 | 3 / 0 | 58 % |
| seyrek, 300 s | 10 | 6 / 4 | 10 / 0 | 31 % |
| seyrek, 1500 s | 10 | 3 / 7 | 10 / 0 | 33 % |
| sık, 300 s | 1 | 1 / 0 | 1 / 0 | 43 % |
| sık, 6000 s | 5 | 4 / 1 | 5 / 0 | 44 % |
| büyük, 300 s | 2 | 2 / 0 | 2 / 0 | 59 % |
| büyük, 3000 s | 8 | 8 / 0 | 8 / 0 | 53 % |

## tam v10 (Trickle kapalı) / mod 0

| küme | ortak biten seed | daha hızlı | daha az radyo | medyan radyo azalması |
|---|---|---|---|---|
| kayıpsız, 20 seed | 20 | 14 / 6 | 12 / 8 | 2 % |
| 0,8, 20 seed | 20 | 20 / 0 | 6 / 14 | -7 % |
| 0,6, 10 seed | 10 | 9 / 1 | 1 / 9 | -22 % |
| seyrek, 300 s | 10 | 9 / 1 | 8 / 2 | 10 % |
| seyrek, 1500 s | 10 | 10 / 0 | 3 / 7 | -4 % |
| sık, 300 s | 10 | 5 / 5 | 1 / 9 | -13 % |
| sık, 6000 s | 10 | 7 / 3 | 4 / 6 | -1 % |
| büyük, 300 s | 10 | 10 / 0 | 6 / 4 | 13 % |
| büyük, 3000 s | 10 | 9 / 1 | 4 / 6 | -10 % |

## tam v10 (Trickle kapalı) / Orchestra

| küme | ortak biten seed | daha hızlı | daha az radyo | medyan radyo azalması |
|---|---|---|---|---|
| kayıpsız, 20 seed | 18 | 10 / 8 | 1 / 17 | -35 % |
| 0,8, 20 seed | 12 | 12 / 0 | 3 / 9 | -17 % |
| 0,6, 10 seed | 0 | 0 / 0 | 0 / 0 | - |
| seyrek, 300 s | 10 | 10 / 0 | 1 / 9 | -35 % |
| seyrek, 1500 s | 10 | 10 / 0 | 0 / 10 | -42 % |
| sık, 300 s | 0 | 0 / 0 | 0 / 0 | - |
| sık, 6000 s | 3 | 3 / 0 | 0 / 3 | -47 % |
| büyük, 300 s | 0 | 0 / 0 | 0 / 0 | - |
| büyük, 3000 s | 6 | 6 / 0 | 2 / 4 | -18 % |

## tam v10 (Trickle kapalı) / Trickle açık tam v10

| küme | ortak biten seed | daha hızlı | daha az radyo | medyan radyo azalması |
|---|---|---|---|---|
| kayıpsız, 20 seed | 20 | 8 / 12 | 8 / 12 | -3 % |
| 0,8, 20 seed | 20 | 11 / 9 | 8 / 12 | -5 % |
| 0,6, 10 seed | 10 | 5 / 5 | 5 / 5 | -7 % |
| seyrek, 300 s | 10 | 5 / 5 | 5 / 5 | 2 % |
| sık, 300 s | 10 | 6 / 3 | 5 / 5 | -6 % |
| büyük, 300 s | 10 | 5 / 5 | 3 / 7 | -5 % |
