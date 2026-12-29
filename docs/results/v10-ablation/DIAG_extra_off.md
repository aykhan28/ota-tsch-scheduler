# Ek ortak hücre kapalıyken neden 9/20? (0,8 kayıplı kanal) — ara not

Durum: teşhis 2 seed'de doğrulandı, kalan seed'lerde doğrulama koşuları sürüyor (runs/ctrl, queue_ctrl.txt). Bu dosya bitmiş sonuç değildir.

## Gözlem (abl08, 20 seed)
600-3600 s aralığında düğümlerin 30 s'lik NET kayıtlarında rank=65535 (ebeveynsiz) oranı (`runs/ctrl/netstat.txt`, `netstat.py`):
- Ek hücreli kollar (tam v10, geçişsiz v10): bütün seed'lerde %0-2,4.
- Ek hücresiz kollar (Orchestra, tam v10'un ek hücre kapalı hali): başarısız seed'lerin hepsinde %11-30; bitirilen seed'lerin çoğunda %0-12.
- Ebeveynsizliğe TSCH senkron kaybı da eşlik ediyor (assoc=0, %3-11).

Zamana göre (`buckets.py`, ebeveynsiz %):

| koşu | 0-150 | 150-300 | 300-450 | 450-600 | 600-900 | 900-1200 | 1200-1800 | 1800-2400 | 2400-3600 |
|---|---|---|---|---|---|---|---|---|---|
| Orchestra s9 (31/49) | 70 | 38 | 23 | 28 | 39 | 39 | 35 | 30 | 24 |
| ek hücre kapalı s10 (30/49) | 82 | 40 | 13 | 14 | 20 | 25 | 29 | 30 | 31 |
| tam v10 s10 (49/49) | 82 | 40 | 10 | 2 | 1 | 0 | 0 | 0 | 0 |
| OTA yok s9 | 70 | 38 | 23 | 18 | 13 | 3 | 0 | 0 | 0 |
| OTA yok s10 | 82 | 40 | 13 | 5 | 4 | 4 | 2 | 0 | 0 |

Yani 0,8 kanalda ağ 300 s'de (OTA'nın başladığı an) henüz kurulmamış: düğümlerin %13-23'ü ebeveynsiz. OTA olmadan ağ 900-1200 s içinde kendi kendine kuruluyor. OTA 300 s'de başlayınca, ek hücre yoksa kurulum durup geri gidiyor; ek hücre varsa kurulum OTA'sız halden bile hızlı bitiyor.

## Kontrol: OTA ağ kurulduktan sonra başlarsa (1500 s)
| koşu | 300 s başlangıç | 1500 s başlangıç |
|---|---|---|
| Orchestra s9 | 31/49 | 49/49, 3906 s |
| ek hücre kapalı s10 | 30/49 | 49/49, 4240 s (25 bağlantı geçti) |

## Yorum (çıkarım, kalan seed'lerde doğrulanacak)
Ek hücre kapalı kolun 9/20'de kalması geçiş mekanizmasının bozukluğu değil, Orchestra'nın kendi zaafı: kayıplı kanalda OTA'nın tek yönlü (unicast) çerçeveleri 31'lik ortak hücreyi dolduruyor, henüz katılmamış düğümlerin RPL ve katılım trafiği geçemiyor. Ek hücre bu unicast trafiği 11'lik hücreye çekip 31'i yayınlara bırakıyor.

Önemli sonuç: 0,8 tablosundaki Orchestra (12/20) ve v8 (18/20) başarısızlıklarının bir kısmı, OTA'nın ağ kurulmadan başlamasından kaynaklanıyor olabilir. Bu bir deney ayarı etkisi. Ağ kurulduktan sonra başlayan karşılaştırma ayrıca raporlanmalı.

## Bekleyen
- v8 (s3, s9), Orchestra (s3,4,6,10,13,16,19) ve ek hücre kapalı kol (s2,3,5,6,9,11,13,14,16,18) 1500 s başlangıçla.
