# v10 ablasyonu, kayıplı kanal success_ratio_rx 0.6 (abl06)

Kurulum: Cooja, 50 düğüm, 180 KB, RPL classic varsayılan, UDGM 50/100 m, alım olasılığı 1-(d/50)^2*(1-oran). Süre = BR ALL DONE (firmware başlangıcından). Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması, yalnız 49/49 biten koşularda. Oranlar yalnız v8 ile ikisinin de bittiği seed'lerde, seed seed eşlenerek.

| kol | koşu | 49/49 | medyan süre | ortalama | %90 | medyan radyo | süre / v8 (medyan) | radyo / v8 (medyan değişim) | geçen bağlantı (ort.) | HAVE gönderilen / kullanılan (ort.) |
|---|---|---|---|---|---|---|---|---|---|---|
| Orchestra, yedek kapalı | 10 | 0 | - s | - s | - s | - s | - | - | 0.0 | - |
| v8 (v10 mod 1) | 10 | 3 | 11047 s | 10425 s | 11129 s | 921 s | - | - | 0.0 | - |
| v10 mod 0 (yalnız ek ortak hücre) | 10 | 10 | 5851 s | 6192 s | 8471 s | 325 s | 0.64 | -58 % | 0.0 | - |
| v10 tam (mod 2 + RX penceresi + Trickle) | 10 | 10 | 4804 s | 5115 s | 6607 s | 371 s | 0.51 | -53 % | 70.1 | 8626 / 2705 |
| tam, Trickle duyurusu kapalı | 10 | 10 | 4732 s | 5032 s | 6372 s | 398 s | 0.50 | -58 % | 75.6 | - |
| tam, RX penceresi kapalı | 10 | 10 | 4901 s | 4899 s | 5878 s | 426 s | 0.50 | -46 % | 67.2 | 8471 / 2601 |
| tam, geçiş kapalı | 10 | 10 | 5890 s | 6147 s | 7892 s | 304 s | 0.61 | -61 % | 0.0 | 8707 / 3008 |
| tam, ek ortak hücre kapalı | 10 | 0 | - s | - s | - s | - s | - | - | 26.1 | - |

Seed başına ALL DONE (s; "-" = 49/49 bitmedi, boş = koşulmadı):

| seed | base | v8 | m0 | full | full-have | full-rxw | full-switch | full-extra |
|---|---|---|---|---|---|---|---|---|
| 1 | - (41/49) | - (30/49) | 6664 | 4669 | 4677 | 4725 | 6744 | - (34/49) |
| 2 | - (9/49) | - (28/49) | 5438 | 5301 | 5416 | 5060 | 6954 | - (14/49) |
| 3 | - (27/49) | - (34/49) | 5877 | 4531 | 4486 | 5483 | 5716 | - (28/49) |
| 4 | - (37/49) | - (27/49) | 5825 | 5679 | 6372 | 4741 | 5236 | - (14/49) |
| 5 | - (34/49) | - (44/49) | 6405 | 4938 | 5877 | 5083 | 6064 | - (31/49) |
| 6 | - (25/49) | 11129 | 8471 | 6607 | 5558 | 5878 | 7346 | - (37/49) |
| 7 | - (27/49) | - (35/49) | 6430 | 4666 | 4399 | 5334 | 7892 | - (32/49) |
| 8 | - (28/49) | 11047 | 5783 | 5610 | 4787 | 3903 | 4463 | - (29/49) |
| 14 | - (42/49) | 9098 | 5792 | 4611 | 4652 | 4522 | 5583 | - (29/49) |
| 19 | - (30/49) | - (25/49) | 5236 | 4534 | 4097 | 4255 | 5473 | - (37/49) |

Not: 0,6 koşuları 0,8'dekinin yaklaşık iki katı uzun sürdüğü için 10 seed ile sınırlandı (1-8, 14, 19). "radyo / v8" sütunu yalnız v8'in bitirdiği 3 seed'e dayanıyor.

## Seed seed karşılaştırma (10 seed, tam v10 açısından kazanılan / kaybedilen)
| karşılaştırma | daha hızlı | daha az radyo |
|---|---|---|
| tam v10 / mod 0 | 10 / 0 | 2 / 8 |
| tam v10 / Trickle kapalı | 5 / 5 | 5 / 5 |
| tam v10 / RX penceresi kapalı | 4 / 6 | 9 / 1 |
| tam v10 / geçiş kapalı | 8 / 2 | 1 / 9 |

## Ne gösteriyor (0,6 kanal)
- Ek ortak hücresi olan bütün kollar 10/10 bitirdi; ek hücresi olmayanlar (Orchestra, ek hücre kapalı v10) 0/10, v8 3/10.
- Geçiş hızı getiriyor (mod 0'a göre 10 seed'in 10'unda daha hızlı, medyan 4804 s'ye 5851 s), karşılığında radyo biraz artıyor (medyan 371 s'ye 325 s).
- RX penceresi yine radyoyu düşürüyor (10'un 9'unda), hıza etkisi iki yönlü.
- Trickle duyurusunun etkisi yine yok denecek kadar az (5/5, 5/5).
- Uyarı: 0,8'deki teşhise göre Orchestra ve v8'in başarısızlıklarının bir kısmı dağıtımın ağ kurulmadan (300 s) başlamasından geliyor olabilir. 0,6'da bu kontrol (geç başlatma) yapılmadı.
