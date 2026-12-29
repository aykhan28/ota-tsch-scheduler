# Ek ortak hücre kapalıyken neden 9/20? (0,8 kayıplı kanal)

Durum: kontrol koşuları bitti (runs/ctrl, 21 koşu). Tek topoloji, tek kanal; sebepler gözleme ve kontrol koşularına dayanıyor, kod düzeyinde her adım izlenmedi.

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
300 s'de takılan bütün koşular, firmware dağıtımı 1500 s'de başlatılarak yeniden koşuldu (Cooja tohumu aynı; ağ kurulumu 1500 s'ye kadar aynı seyrediyor). Zaman sınırı aynı 14400 s, yani geç başlayanların 1200 s daha az süresi var.

| kol | 300 s başlangıçta takılan seed'ler | 1500 s başlangıçta 49/49 |
|---|---|---|
| Orchestra | 3, 4, 6, 9, 10, 13, 16, 19 | 8/8 |
| v8 | 3, 9 | 2/2 |
| tam v10, ek hücre kapalı | 2, 3, 5, 6, 9, 10, 11, 13, 14, 16, 18 | 8/11 (s9 41/49, s11 38/49, s14 42/49) |

Geç başlayan Orchestra koşularının süreleri 3885-7193 s (seed seed `runs/ctrl/*/summary.txt`).

## İkinci sebep: ek hücre yokken geçiş istekleri cevapsız kalıyor
Ebeveyn, özel hücreye geçiş isteğini (LINKMODE) 31'lik ortak hücreden gönderiyor; 5 denemede cevap gelmezse vazgeçiyor ve bir sonraki 32 çerçevelik pencerede yeniden soruyor (bekleme yok).

| kol (0,8, 300 s başlangıç, 20 seed) | istek / koşu | vazgeçme / koşu |
|---|---|---|
| tam v10 (ek hücreli) | 32-54 | 0-14 |
| tam v10, ek hücre kapalı | 33-269 | 8-218 |

Geç başlatmada takılan üç koşunun hepsinde vazgeçme sayısı çok yüksek (96, 107, 233); bitenlerde 1-75. fx-late s9'da ağ 1200 s'de tamamen kurulmuşken (%0 ebeveynsiz) dağıtım başladıktan sonra 2400 s civarı ebeveynsiz oranı %13-14'e geri çıkıyor. Çıkarımım: ek hücre yokken 31'lik hücre zaten dolu, istekler kayboluyor, tekrar tekrar sorulan istekler de o hücreye ek yük bindiriyor.

## Sonuç
1. Ek hücre kapalı kolun 9/20'de kalmasının ana sebebi geçiş mekanizması değil, Orchestra'nın kendi zaafı: 0,8 kanalda dağıtım 300 s'de, ağ kurulmadan başlıyor; ek hücre yoksa OTA'nın tek yönlü (unicast) çerçeveleri 31'lik ortak hücreyi doldurup kurulumu durduruyor. Ek hücre bu trafiği 11'lik hücreye çekip 31'i yayınlara bırakıyor.
2. İkinci, daha küçük sebep geçişin kendisi: ek hücre yokken istekler cevapsız kalıyor ve vazgeçmeden sonra beklemeden yeniden soruluyor. Ağ kurulduktan sonra başlasa bile 11 seed'den 3'ünde takıldı. (Önerim, uygulanmadı: vazgeçmeden sonra birkaç pencere sormamak.)
3. Deney ayarı uyarısı: 0,8 tablosundaki Orchestra (12/20) ve v8 (18/20) başarısızlıkları dağıtımın ağ kurulmadan başlamasından geliyor; ağ kurulduktan sonra başlayınca bu seed'lerin hepsi bitti. Ek hücreli v10 kolları ise her iki durumda da 20/20. Son tabloda iki başlangıcın ayrı gösterilmesini öneriyorum.

Betikler: `scripts/run_ctrl.sh` (noota, base-late, fx-late, v8-late), `queue_ctrl.sh`; analiz `runs/ctrl/netstat.py`, `buckets.py`.
