# Tek özet tablo (son sürüm, 28 Dec 05:52 UTC; bütün kollar 20 seed)

Senaryo: Cooja, 50 düğüm (1 BR), kayıpsız UDGM, 180 KB imaj, RPL Classic storing, varsayılan RPL ayarları (aksi yazılmadıkça), seed 1-20. Süre = BR'nin ALL DONE süresi (firmware başlangıcından). Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması. END yayılması = ALL DONE'dan son düğümün END satırına. Oranlar yalnız v8'in de 49/49 bitirdiği seed'lerde.

| Kol | koşu | 49/49 | medyan süre | ortalama | %90 | medyan radyo | medyan END yayılması | süre oranı / v8 (medyan) | radyo düşüşü / v8 (medyan) |
|---|---|---|---|---|---|---|---|---|---|
| v8 (repo, varsayılan RPL) | 20 | 19 | 3150 s | 3624 s | 4890 s | 322 s | 31 s | - | - |
| Orchestra, OTA yedek kaynak açık (repo baseline) | 20 | 5 | 8685 s | 7884 s | 8747 s | 232 s | 32 s | 2.01 | 28 % |
| Orchestra, yedek kapalı | 20 | 18 | 3276 s | 3734 s | 4866 s | 136 s | 33 s | 1.18 | 56 % |
| Orchestra, yedek kapalı, ortak hücre 11 sürekli | 20 | 20 | 3772 s | 3793 s | 4715 s | 183 s | 14 s | 1.17 | 42 % |
| Orchestra, yedek kapalı, DIO tavanı ~65 s | 20 | 19 | 3683 s | 4020 s | 6089 s | 133 s | 41 s | 1.21 | 57 % |
| v8, DIO tavanı ~65 s | 20 | 20 | 3573 s | 4043 s | 5596 s | 373 s | 42 s | 1.16 | -17 % |
| v9a (RX penceresi yalnız istek açıkken) | 20 | 20 | 3107 s | 3951 s | 7095 s | 226 s | 31 s | 1.02 | 29 % |
| v9b (v9a + TX hücreleri sabit) | 20 | 19 | 3022 s | 3440 s | 5373 s | 239 s | 34 s | 1.01 | 25 % |
| Ek ortak hücre 11, güncelleme sırasında (31 kalıyor) | 20 | 20 | 3335 s | 3430 s | 4299 s | 188 s | 30 s | 1.20 | 40 % |
| Ortak hücre 31→11, düğüm başına geçiş | 20 | 0 | - s | - s | - s | - s | - s | - | - |
| Ortak hücre 31→11, eşzamanlı geçiş (kehanet) | 20 | 20 | 3222 s | 3374 s | 3886 s | 170 s | 1550 s | 1.12 | 42 % |
| Önce duyur, sonra geç, 60 s pay | 20 | 19 | 5880 s | 6535 s | 9941 s | 170 s | 1681 s | 2.31 | 50 % |
| Önce duyur, sonra geç, 300 s pay | 20 | 20 | 4573 s | 5160 s | 7480 s | 190 s | 1324 s | 1.21 | 45 % |
| Kira (geçiş ve dönüş zamanı önceden, 300 s pay, 5200 s + uzatma) | 20 | 20 | 4419 s | 4672 s | 7335 s | 192 s | 14 s | 1.17 | 36 % |

Notlar:
- Duyur-geç ve kira kollarında süreye duyuru payı (300 s; 60 s paylı kolda 60 s) dahil değil; firmware o kadar geç başlıyor.
- Geçici-ayar kollarının bir kısmında simülasyon ALL DONE'dan 1800 s sonra duruyor (LOG 33j); bu koşularda END yayılması en az değer olarak okunmalı.
- Boştaki ağ (güncellemesiz) radyo görev döngüsü, seed 1/3/4/12/14 ortalaması: Orchestra = v8 %4,57; sürekli ortak hücre 11 %5,77 (LOG 33q).
- Tek senaryo ve kayıpsız kanal: sonuçlar bu ağa özgü.
