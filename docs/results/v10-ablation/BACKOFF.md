# Ek ortak hücre kapalı kol: vazgeçme sonrası bekleme (0,8 kanal)

Ne değişti: ebeveyn, özel hücreye geçiş isteğinden (5 denemede cevap yok) vazgeçince, o bağlantı için eşiği aşan sonraki 4 pencerede yeniden sormuyor. Derleme bayrağı `OTA_V10_CONF_LM_BACKOFF=4` (commit f00e8c4); varsayılan 0 ve 0 iken kod öncekiyle birebir aynı (önişlemci dışında). 4 değeri benim seçimim, taranmadı. Diğer her şey "tam v10, ek ortak hücre kapalı" kolu. Koşular: runs/ctrlbo (run_ctrl.sh kolları fx-bo, fx-bo-late).

## Sonuç
- Dağıtım 300 s'de başlarken (ağ kurulmadan): 10/20 bitti, beklemesiz kol 9/20. Seed'lerin bir kısmı düzeldi (11, 14, 18), bir kısmı bozuldu (8, 19); net fark yok. İstek sayısı ortalama ~%40 azaldı ama ağın kurulamaması sorunu duruyor.
- Dağıtım 1500 s'de başlarken (ağ kurulduktan sonra), beklemesiz kolun takıldığı 3 seed'in 3'ü de bitti (seed 9: 7225 s, 11: 3412 s, 14: 12792 s). Seed 14 sınıra (14400 s) yakın bitti.
- Yorum: bekleme, ağ kurulduktan sonraki ikinci sorunu (cevapsız isteklerin 31'lik hücreyi doldurması) gideriyor gibi; ama ana sorun olan erken başlangıçta işe yaramıyor. Ek ortak hücre hâlâ gerekli. Sadece 3 seed'lik geç başlatma verisi var.

## 300 s başlangıç, 20 seed
| seed | bekleme yok (ablasyon) | 4 pencere bekleme |
|---|---|---|
| 1 | 4794 s, istek 163, vazgeçme 127 | 6957 s, istek 69, vazgeçme 46 |
| 2 | takıldı 35/49, istek 136, vazgeçme 107 | takıldı 39/49, istek 113, vazgeçme 87 |
| 3 | takıldı 44/49, istek 172, vazgeçme 140 | takıldı 32/49, istek 110, vazgeçme 96 |
| 4 | 3463 s, istek 33, vazgeçme 8 | 3716 s, istek 44, vazgeçme 12 |
| 5 | takıldı 35/49, istek 232, vazgeçme 203 | takıldı 48/49, istek 116, vazgeçme 88 |
| 6 | takıldı 37/49, istek 198, vazgeçme 170 | takıldı 36/49, istek 105, vazgeçme 85 |
| 7 | 4500 s, istek 129, vazgeçme 95 | 4826 s, istek 34, vazgeçme 7 |
| 8 | 7563 s, istek 173, vazgeçme 123 | takıldı 48/49, istek 108, vazgeçme 78 |
| 9 | takıldı 37/49, istek 133, vazgeçme 106 | takıldı 43/49, istek 111, vazgeçme 90 |
| 10 | takıldı 30/49, istek 202, vazgeçme 185 | takıldı 34/49, istek 85, vazgeçme 68 |
| 11 | takıldı 48/49, istek 269, vazgeçme 195 | 7687 s, istek 98, vazgeçme 67 |
| 12 | 4036 s, istek 37, vazgeçme 11 | 4692 s, istek 48, vazgeçme 16 |
| 13 | takıldı 31/49, istek 261, vazgeçme 218 | takıldı 36/49, istek 133, vazgeçme 100 |
| 14 | takıldı 44/49, istek 257, vazgeçme 218 | 10622 s, istek 109, vazgeçme 84 |
| 15 | 5357 s, istek 41, vazgeçme 9 | 4645 s, istek 39, vazgeçme 8 |
| 16 | takıldı 37/49, istek 184, vazgeçme 163 | takıldı 34/49, istek 119, vazgeçme 92 |
| 17 | 4143 s, istek 50, vazgeçme 18 | 4898 s, istek 71, vazgeçme 42 |
| 18 | takıldı 46/49, istek 238, vazgeçme 203 | 6579 s, istek 76, vazgeçme 47 |
| 19 | 7337 s, istek 159, vazgeçme 123 | takıldı 34/49, istek 122, vazgeçme 107 |
| 20 | 6458 s, istek 126, vazgeçme 78 | 4043 s, istek 41, vazgeçme 12 |

## 1500 s başlangıç, beklemesiz kolun takıldığı seed'ler
| seed | bekleme yok | 4 pencere bekleme |
|---|---|---|
| 9 | takıldı 41/49, istek 143, vazgeçme 107 | 7224 s, istek 60, vazgeçme 36 |
| 11 | takıldı 38/49, istek 146, vazgeçme 96 | 3412 s, istek 30, vazgeçme 2 |
| 14 | takıldı 42/49, istek 254, vazgeçme 233 | 12792 s, istek 121, vazgeçme 94 |
