# OTA Firmware Yayımı — 1. Aşama (Cooja simülasyonu)

Border router (BR) yeni firmware aldığında bunu tüm ağa duyurur. Duyuruyu alan
her düğüm **güncelleme moduna** geçer (TSCH scheduler'ına haber verilir), 180 KB'lık
imajı RPL ağacı boyunca sayfa sayfa alır ve doğrular. Herkes bitirince BR **END**
duyurusu yapar ve düğümler eski (normal) konfigürasyona döner.

Bu aşamada **flash yazımı yok**; imaj RAM'de tutulur (Cooja mote). Scheduler başka
biri tarafından yazılacak; bu paket ona iki kanca (hook) fonksiyonu ile teslim edilir.

## Dizin yapısı

| Dosya | İçerik |
|---|---|
| `ota-node.c` | Uygulama. `node_id == 1` → BR (RPL root + TSCH koordinatör + imaj kaynağı) |
| `ota.h` / `ota.c` | Protokol: Trickle duyuru, sayfa bazlı pull transferi, DONE/END |
| `ota-msg.h` | Mesaj formatları (tel üzerindeki yapı) |
| `ota-image.h` / `ota-image.c` | İmaj deposu (RAM), CRC16/CRC32, XOR parity |
| `ota-sched.h` | **Scheduler arayüzü** (`ota_sched_update_begin/end`) |
| `ota-sched-default.c` | Kancaların sadece log basan *weak* varsayılanları |
| `tsch-stale-watchdog.c` | Silinmiş TSCH hücresine bağlı kalıp kuyruğu tıkayan paketleri temizleyen bekçi (aşağıda) |
| `project-conf.h` | TSCH / RPL / Orchestra / Energest ayarları |
| `gen-csc.py` | 1+N rastgele, bağlı topoloji üreten Cooja `.csc` üreteci |
| `ota-sim.csc` | Hazır senaryo: 1 BR + 49 düğüm, 200×200 m, 180 KB |
| `test-small.csc` | Hızlı duman testi: 1 BR + 9 düğüm, 16 KB |
| `analyze.py` | Log özetleyici (süreler, hatalar, Energest, CSV) |
| `viz.py` + `viz-template.html` | `.csc` + log'dan tek dosyalık interaktif ağ gözlemcisi (HTML) üretir |

Contiki-NG, bir üst dizindeki `../contiki-ng` klonundan kullanılır (`CONTIKI ?= ../contiki-ng`).

## Hızlı başlangıç

```bash
cd ota-sim
make TARGET=cooja                         # derleme kontrolü

# GUI ile
../contiki-ng/tools/cooja/gradlew -p ../contiki-ng/tools/cooja run \
    --args="--contiki=$(realpath ../contiki-ng) $(realpath ota-sim.csc)"

# Headless (log: logs/COOJA.testlog)
mkdir -p logs
../contiki-ng/tools/cooja/gradlew -p ../contiki-ng/tools/cooja run \
    --args="--no-gui --contiki=$(realpath ../contiki-ng) --logdir=$(realpath logs) $(realpath ota-sim.csc)"

python3 analyze.py logs/COOJA.testlog --csv logs/nodes.csv
```

Farklı topoloji / kayıp / hata enjeksiyonu:

```bash
python3 gen-csc.py --nodes 49 --area 200 --seed 3            # başka rastgele yerleşim
python3 gen-csc.py --rx-ratio 0.9 -o lossy.csc                # %10 paket kaybı (UDGM)
python3 gen-csc.py --biterr 50 -o biterr.csc                  # alınan DATA'ların %0.5'inde bit çevir
python3 gen-csc.py --nodes 9 --area 100 --image-kb 16 -o test-small.csc
```

BR, açılıştan `OTA_CONF_START_DELAY` (300 s; RPL/TSCH oturması için) sonra güncellemeyi
başlatır. Cooja'da BR'nin seri portuna `ota start` yazarak elle de başlatılabilir
(`ota end` ile zorla bitirilebilir); her `ota start` versiyonu bir artırır.

### Görselleştirme

```bash
python3 viz.py -d "Clean 32 KB|Temiz 32 KB" ota-sim.csc logs/COOJA.testlog \
               -d "Lossy|Kayıplı"          lossy.csc   logs-lossy/COOJA.testlog \
               --standalone -o ota-viz.html
```

Sayfa İngilizce açılır, sağ üstte EN/TR seçici vardır (seçim tarayıcıda hatırlanır).
Etiketlerde `|` ile İngilizce ve Türkçe karşılık verilebilir. `--standalone` web
sunucusunda (ör. lab sayfası) doğrudan barındırılabilecek tam bir HTML belgesi üretir;
dış bağımlılık yalnızca Google Fonts'tur (yoksa sistem fontlarına düşer). Dizindeki
`ota-viz.html` dört veri setini (temiz 32 KB + NET logu, 180 KB, %5 kayıp, %0.5 bit hatası)
içeren hazır sürümdür.

Katmanlar: **Fiziksel** (UDGM menzil grafiği, BR'ye hop), **MAC/TSCH** (Orchestra gönderici
tabanlı hücreler `ts = id mod 17`, `ch = alıcı id mod 14 + 2`, girişim menzilinde çakışan
linkler), **RPL** (tercihli ebeveyn, rank, ebeveynsiz/döngüdeki düğümler, seçili düğümün
köke rotası ve storing modda tuttuğu alt ağaç rotaları), **OTA** (doğrulanmış sayfa, faz,
yedek kaynak), **Enerji** (Energest radyo görev döngüsü). Zaman kaydırıcı / oynatma, düğüme
tıklayınca sayfa-rank-radyo grafikleri ve olay listesi. Kısayollar: `1–5` katman, `Space`
oynat, `←/→` 30 s. OTA öncesi RPL durumunu da görmek için düğümler açılıştan itibaren 30 s'de
bir `NET` satırı basar (`OTA_CONF_NET_STATUS_PERIOD`).

## Protokol

```
 BR                       düğüm A (1 hop)            düğüm B (2 hop, ebeveyni A)
  |--ANNOUNCE(UPDATE)~~~~~~>|  (Trickle, ff02::1)       |
  |                         |--ANNOUNCE(UPDATE)~~~~~~~~>|
  |                    ota_sched_update_begin()    ota_sched_update_begin()
  |<--REQ(p=0, mask)--------|                           |
  |--DATA(p0,c0..c15,P)---->|                           |
  |                     [sayfa 0 doğrulandı]            |
  |<--REQ(p=1)--------------|<--REQ(p=0)----------------|
  |--DATA(p1,...)---------->|--DATA(p0,...)------------>|   (pipeline)
  |           ...           |<--REQ(p=k)----------------|
  |                         |--NOTREADY(have=k)-------->|   (B bekler, sonra tekrar sorar)
  |<--DONE(node, crc32)-----|                           |
  |--DONE_ACK-------------->|                           |
  |   ... 49 düğümün hepsi DONE ...                     |
  |--ANNOUNCE(END)~~~~~~~~~>|~~~~~~~~~~~~~~~~~~~~~~~~~~>|
                       ota_sched_update_end()     ota_sched_update_end()
```

1. **Duyuru (güncelleme etiketi):** `ANNOUNCE{phase, version, image_size, image_crc32,
   num_pages, chunk_size, chunks_per_page}` link-local broadcast ile, **Trickle**
   (RFC 6206, Imin = 2 s, Imax = 2 s·2⁷, k = 2) kullanılarak taşkın ile yayılır. Yeni bilgi
   gelince Trickle Imin'e çekilir, böylece duyuru hop başına ~1-2 s'de yayılır. Tutarlı
   duyuru duyan düğüm kendi yayınını bastırır; geç katılan düğümler de bir sonraki Trickle
   yayınında yakalar.
   **Unicast yedek:** Yayınların hepsini kaçıran bir düğüm, bilmediği bir versiyon için
   çocuğundan `REQ` aldığında ona `ANN_REQ` gönderir ve duyuruyu ACK'li unicast olarak
   alır. Aynı şekilde END'i kaçıran düğüme, REQ gönderdiği komşu ya da DONE gönderdiği BR
   END duyurusunu unicast olarak iletir.
2. **Hazırlık:** Duyuruyu alan düğüm depoyu siler (flash'ta "erase" karşılığı),
   sayaçları sıfırlar, Energest anlık görüntüsü alır ve `ota_sched_update_begin()` çağırır.
3. **Transfer — alıcı güdümlü, ağaç tabanlı, pipeline'lı (Deluge/MNP benzeri):**
   * İmaj 1024 B'lık **sayfalara**, sayfalar 64 B'lık 16 **parçaya** (chunk) bölünür;
     180 KB = 180 sayfa = 2880 parça.
   * Her düğüm *yalnızca RPL tercihli ebeveyninden* (`uip_ds6_defrt_choose()`) sırayla
     sayfa ister (`REQ{page, eksik-parça bitmask'i}`). Ebeveyn değişirse sonraki istek
     otomatik yeni ebeveyne gider.
   * Bir düğüm bir sayfayı doğruladığı anda o sayfayı kendi çocuklarına servis eder →
     imaj ağaç boyunca boru hattı gibi akar; BR'den her düğüme ayrı uçtan uca akış yoktur.
   * Ebeveyn sayfaya henüz sahip değilse `NOTREADY{pages_have}` döner; çocuk 2.5–5 s
     bekleyip tekrar sorar.
   * **Yedek kaynak:** Kaynak `OTA_STALL_LIMIT` (6) tur boyunca ilerleme sağlamazsa
     (NOTREADY / zaman aşımı; ör. geçici RPL döngüsü ya da ebeveyn kaybı), IPv6 komşu
     tablosundaki diğer komşular sırayla denenir (Deluge benzeri). Yedek kaynaktan
     `OTA_ALT_PAGES` (10) sayfa alındıktan sonra tekrar RPL ebeveynine dönülür.
   * Parça gelmezse `OTA_REQ_TIMEOUT` (6 s) sonra yalnızca **eksik** parçalar istenir
     (seçici NACK).
   * **OTA en düşük öncelikli trafiktir:** Gönderici MAC kuyruğunda aynı anda (tüm
     çocuklar için toplam) en fazla **bir** OTA çerçevesi tutar; ebeveyne / TSCH zaman
     kaynağına giden bir paket (keep-alive, DAO, REQ, DONE) bekliyorsa yeni OTA çerçevesi
     kuyruğa koymaz (en fazla `OTA_MAC_IDLE_MAX_WAIT` = 3 s). Ayrıca `queuebuf` havuzunda
     `OTA_QUEUEBUF_RESERVE` (4) boş yer bırakır. Çocuklar arasında adaleti OTA sunucusunun
     round-robin'i sağlar. (Neden: bkz. "Ağ kararlılığı bulguları".)
4. **Bitiş:** Tüm sayfalar gelince imajın CRC32'si duyurudaki ile karşılaştırılır. Eşleşirse
   düğüm BR'ye `DONE` gönderir (ACK gelene kadar 10–20 s'de bir tekrar). Eşleşmezse imaj
   baştan alınır.
5. **Normale dönüş:** BR, `OTA_EXPECTED_NODES` (49) düğümün hepsinden DONE alınca veya
   `OTA_GLOBAL_TIMEOUT` (6 saat) dolunca `ANNOUNCE(END)` yayar. Düğümler bekleyen işleri
   temizler, istatistik ve Energest özetini basar, `ota_sched_update_end()` çağırır.

### Bütünlük: checksum, parity ve CRC katmanları

| Katman | Mekanizma | Ne yakalar / ne yapar |
|---|---|---|
| Çerçeve | IEEE 802.15.4 FCS (CRC16) + TSCH ACK/yeniden iletim (7) | Radyo seviyesinde bozuk çerçeveler |
| Mesaj | Her mesajın sonunda **CRC16-CCITT** (DATA'da başlık + veri) | FCS'den kaçan / bellekte bozulan veriler → parça atılır, tekrar istenir |
| Sayfa (FEC) | Sayfa başına **XOR parity** parçası (`OTA_USE_PARITY`) | Bir sayfada *tek* kayıp parça, istek turu olmadan yeniden kurulur |
| Sayfa | Sayfanın **CRC16**'sı her DATA başlığında | Yanlış birleştirme / farklı kaynak karışması → sayfa baştan istenir |
| İmaj | Tüm imajın **CRC32** (IEEE)'si BR duyurusunda | Uçtan uca doğrulama; ebeveynde oluşmuş bozulmayı da yakalar |

> CRC'ler kazara bozulmaya karşıdır, **saldırıya karşı değildir**. Gerçek dağıtımda
> duyurunun BR anahtarıyla imzalanması (ör. ECDSA P-256, `os/lib/ecc*`) ve imajın SHA-256
> özetinin imzalı duyuruya konması gerekir (2. aşama).

Hata yolunu sınamak için `OTA_BITERR_PER_10K` (Makefile / `gen-csc.py --biterr`) alınan
DATA mesajlarının bir kısmında rastgele bir bit çevirir; `STATS` satırındaki `crc_err`,
`parity_fix`, `page_err` sayaçlarında görülür.

## Scheduler'a teslim arayüzü

`ota-sched.h`:

```c
void ota_sched_update_begin(const ota_info_t *info);           /* güncelleme moduna gir */
void ota_sched_update_end(const ota_info_t *info, uint8_t image_ok); /* normale dön */
```

Scheduler kendi dosyasında (ör. `ota-sched-tsch.c`) bu iki fonksiyonu **güçlü** sembol
olarak tanımlar ve Makefile'da `PROJECT_SOURCEFILES += ota-sched-tsch.c` satırını açar;
`ota-sched-default.c`'deki weak sürümler otomatik devre dışı kalır. Her iki kanca da
process bağlamında çağrılır. BR'de de çağrılırlar.

Scheduler'ın sorgulayabileceği durum:

```c
ota_is_update_active();   /* UPDATE ile END arasında 1 */
ota_get_info();           /* versiyon, boyut, sayfa sayısı ... */
ota_pages_complete();     /* doğrulanmış sayfa sayısı (çocuklara servis edilebilen) */
ota_get_stats();          /* sayaçlar */
```

Trafik deseni (scheduler tasarımı için): veri **ebeveyn → çocuk** yönünde, link-local
unicast, tek çerçeve (≈ 75 B uygulama yükü + başlıklar, fragmentasyon yok), burst halinde
(sayfa başına 17 çerçeve); ters yönde sayfa başına 1 küçük REQ. DONE/DONE_ACK çok seyrek.

## Önerilen konfigürasyonlar

### Yayım (transmission) stratejisi — neden "ağaç üzerinde pull + pipeline"

| Strateji | Artı | Eksi | Karar |
|---|---|---|---|
| BR'den her düğüme uçtan uca unicast | Basit | BR çevresi 49 × 180 KB taşır; derin düğümlerde hop sayısı kadar tekrar; en kötü ölçeklenen | ✗ |
| Broadcast taşkın (her parça herkese) | Az iletim (ideal) | TSCH'de broadcast yalnızca ortak paylaşımlı slotlarda, ACK'siz, çarpışmalı; kayıp telafisi pahalı | ✗ (yalnızca duyuru için) |
| MPL / SMRF multicast | Standart | Yine ACK'siz; büyük veri için güvenilirlik ayrı katman ister | ✗ |
| **Ebeveynden pull, sayfa bazlı pipeline (seçilen)** | ACK'li TSCH unicast, RPL ağacını ve Orchestra'nın ebeveyn-çocuk hücrelerini kullanır, hop başına bir kez iletim, sayfa düzeyinde boru hattı, seçici NACK | Ebeveyn başına çocuk sayısı kadar tekrar (broadcast'e göre) | ✓ |
| Deluge tarzı komşudan (ebeveyn şartı olmadan) pull | Ağaçtan bağımsız | Daha karmaşık; RPL zaten ağacı veriyor | Gelecekte |

Sayfa boyutu 1024 B seçildi: 16 parça + 1 parity tek bir 32-bit bitmask'e sığar ve
pipeline adımı ile istek ek yükü dengelenir. 64 B parça, link-local IPHC + UDP
sıkıştırmasıyla tek 127 B 802.15.4 çerçevesine sığar (6LoWPAN fragmentasyonu kapalı;
TSCH'de fragment kaybı tüm paketi kaybettirir).

### RPL

* **RPL Classic, storing mode** (`RPL_MOP_STORING_NO_MULTICAST`, varsayılan
  `OTA_RPL_STORING=1`): ebeveyn çocuklarını rota tablosunda bilir; Orchestra'nın
  `unicast_per_neighbor_rpl_storing` kuralı ebeveyn↔çocuk hücrelerini buna göre kurar.
  `OTA_RPL_STORING=0` ile RPL Lite (non-storing) + `rpl_ns` kuralı seçilebilir, ancak
  testlerde belirgin şekilde kötü sonuç verdi (aşağıdaki tablo).
* **MRHOF + ETX**, probing açık: kötü linkleri ebeveyn seçiminden uzak tutar.
* DIO Trickle: Imin = 2¹² ms (≈4 s), 8 doubling. **Güncelleme sırasında DODAG'ı resetlemeyin**
  (global repair / versiyon artışı yok) — ebeveyn değişimi pipeline'ı bozar. MRHOF
  histerezisi `rpl-mrhof.c` içinde sabit (`PARENT_SWITCH_THRESHOLD 96`, ETX 0.75);
  güncelleme süresince daha kararlı ağaç isteniyorsa artırılabilir.
* `NBR_TABLE_CONF_MAX_NEIGHBORS 24`, `NETSTACK_MAX_ROUTE_ENTRIES 64` (BR tüm ağın rotalarını
  tutar).

### Ağ kararlılığı bulguları (scheduler için önemli)

OTA başlamadan önce ağ sorunsuz (300 s boyunca hiç RPL/TSCH uyarısı yok). OTA başlayınca,
Orchestra'nın varsayılan programında aşağıdaki sorunlar ortaya çıktı:

1. **Tıkanma çöküşü:** Alıcı tabanlı (receiver-based) Orchestra'da bir düğümün tek Rx
   hücresini hem ebeveyninden gelen OTA verisi hem de çocuklarından gelen REQ/DAO
   paylaşıyor. OTA burst'leri DAO'ları ve TSCH keep-alive'larını boğuyor → `local repair
   (DAO max rtx)`, `TSCH leaving the network`, ETX şişmesi, eski DIO bilgisiyle
   **kalıcı RPL döngüleri** (ör. 42→33→26→42; çocuk rank 545 iken ebeveyn rank 689).
   Döngüdeki düğümler birbirinden sayfa bekleyip kilitleniyordu.
2. **Head-of-line blocking:** Orchestra paketi kuyruğa girerken belirli bir
   (slotframe, timeslot) hücresine bağlar (`TSCH_WITH_LINK_SELECTOR`). RPL komşusu
   değişip o hücre silinirse paket asla gönderilemez ve o komşuya giden *tüm* trafiği
   bloke eder. Ayrıca `rpl_ns` kuralı, aynı slota hash'lenen komşulardan biri silinince
   ortak Tx hücresini de siliyor. `tsch-stale-watchdog.c` 2 s'de bir kuyruk başlarını
   kontrol edip hücresi olmayan paketleri `MAC_TX_ERR` ile düşürür (üst katman yeniden
   gönderir). **Scheduler güncelleme modunda hücre ekleyip silerken aynı sorunla
   karşılaşacaktır** — bu bekçiyi açık tutun ya da hücre silerken o hücreye bağlı
   paketleri yeniden etiketleyin.

3. **Paylaşımlı hücrede açlık:** Gönderici tabanlı Orchestra'da düğümün tek Tx hücresi
   paylaşımlı; TSCH bu hücrede komşu tablosundaki **ilk** paketli komşuyu seçiyor
   (`tsch_queue_get_unicast_packet_for_any`). Kuyruğa sürekli OTA çerçevesi konursa
   tablodaki sıraya göre bir çocuk diğerlerini, OTA ise ebeveyne giden keep-alive/DAO'yu
   aç bırakıyor → senkron kaybı. Çözüm: OTA'yı en düşük öncelik yapan kural (yukarıda).
   Bu kural küçük testte (1+9 düğüm) en yavaş düğümün süresini 485 s'den 185 s'ye indirdi.
4. **Yayın kaçırma:** Yoğun bölgede Trickle bastırması (k = 2) nedeniyle az sayıda duyuru
   yayını yapılıyor; çok çocuklu ve yoğun trafikli iki düğüm (4 ve 36) 90 dk boyunca hiçbir
   duyuru yayınını almadı (DIO yayınlarını seyrek de olsa alıyorlardı) ve tüm alt ağaçları
   güncellemeye başlayamadı. Çözüm: `ANN_REQ` unicast yedeği (yukarıda).

**Asıl senaryo — 180 KB, 1 BR + 49 düğüm, temiz kanal** (log: `logs-180kb/`):

| İmajı doğrulayan / END alan | BR `ALL DONE` (OTA başlangıcından) | Düğüm başı süre (min / ortanca / max) | Radyo görev döngüsü (ort. / max) |
|---|---|---|---|
| 49/49 / 50/50 | 5586 s (~93 dk) | 523 / 3028 / 5346 s | %5.0 / %22.4 |

141 120 parça alındı (226 kopya, 4 parity onarımı, 0 CRC/sayfa/imaj hatası). Süre, normal
Orchestra programının hücre kapasitesiyle sınırlı; güncelleme modu scheduler'ının hedefi bu.

Yapılandırma karşılaştırması — 32 KB imaj, aynı 1+49 topoloji, 45 dk simülasyon
(OTA t = 300 s'de başlar; o aşamada henüz öncelik kuralı ve `ANN_REQ` yoktu):

| Yapılandırma | İmajı doğrulayan | Not |
|---|---|---|
| A: storing + gönderici tabanlı Orchestra + pencere 3 | 47/49 | |
| B: storing + alıcı tabanlı + pencere 1 | 17/49 | DAO/keep-alive kayıpları |
| C: RPL Lite + `rpl_ns` + pencere 1 | 23/49 | bekçi 18 479 paket düşürdü |
| D: storing + gönderici tabanlı + pencere 1 | 49/49 | sonuçlar koşudan koşuya çok değişken |

Son sürüm (D + OTA en düşük öncelik + `ANN_REQ`/END unicast yedekleri), 32 KB, 90 dk sınır:

| Senaryo | İmajı doğrulayan / END alan | BR `ALL DONE` | Düğüm başı süre (min / ortanca / max) | Bütünlük sayaçları |
|---|---|---|---|---|
| Temiz kanal | 49/49 / 50/50 | 1820 s | 93 / 681 / 1529 s | parity onarımı 3 |
| %5 alım kaybı (`--rx-ratio 0.95`) | 49/49 / 50/50 | 4503 s | 97 / 593 / 4446 s | parity onarımı 8 |
| Bit hatası %0.5 (`--biterr 50`) | 49/49 / 50/50 | 1598 s | 93 / 719 / 1436 s | 171 CRC hatası yakalandı, 147'si parity ile onarıldı, 0 sayfa/imaj hatası |

Her koşuda ~10 düğüm Trickle duyurusunu kaçırıp `ANN_REQ` ile yakaladı. Güncelleme
süresince ortalama radyo görev döngüsü %4.2–5.5 (en yüksek: BR çevresindeki düğümler, %10–21).

Gönderici tabanlı (sender-based) modda her düğüm yalnızca kendi hücresinde gönderir; bir
ebeveynin OTA burst'ü başkalarının REQ/DAO/keep-alive trafiğiyle çarpışmaz. Bu yüzden
varsayılan `ORCHESTRA_SENDER_BASED=1`.

### TSCH — normal mod (bu simülasyonda kullanılan baz)

| Ayar | Değer | Neden |
|---|---|---|
| Hopping sequence | `TSCH_HOPPING_SEQUENCE_16_16` | Çok kanal ofseti → eşzamanlı unicast hücreler çarpışmaz |
| Orchestra kuralları | `eb_per_time_source`, `unicast_per_neighbor_rpl_storing`, `default_common` | Ebeveyn↔çocuk unicast hücreleri |
| `ORCHESTRA_CONF_UNICAST_SENDER_BASED` | 1 | Her düğüm kendi hücresinde gönderir → OTA burst'ü kontrol trafiğiyle çarpışmaz |
| EB / common / unicast slotframe | 397 / 31 / 17 | Orchestra varsayılanları (düşük görev döngüsü) |
| `TSCH_CONF_MAC_MAX_FRAME_RETRIES` | 7 | Unicast parçaların MAC'te kurtarılması |
| Keep-alive | 12 s (max 60 s), adaptive timesync | Senkronu korur |
| `QUEUEBUF_CONF_NUM` | 16 | Komşu başına TSCH kuyruğu da 16 olur |
| 6LoWPAN fragmentasyonu | kapalı | Tüm OTA mesajları tek çerçeve |

Bu bazla bir düğümün gönderim kapasitesi ≈ 1 çerçeve / 17 slot = **~5.9 parça/s ≈ 375 B/s**
ve bu, gönderici tabanlı modda o düğümün *tüm çocukları arasında paylaşılır*. 180 KB hop
başına en az ~8.5 dk; birkaç çocuklu ebeveynlerde katları. Transfer süresinin asıl
belirleyicisi budur — güncelleme modu scheduler'ının asıl kazanç alanı.

### TSCH — güncelleme modu için scheduler'a öneriler

1. **Ebeveyn→çocuk yönünde ayrılmış (dedicated) Tx hücreleri:** her çocuk için unicast
   slotframe'i kısaltın (17 → 7 veya 5) ya da ayrı bir "OTA slotframe" (ör. 11 slot)
   ekleyip çocuk başına 2-3 hücre verin. Throughput hücre sayısıyla doğrusal artar.
2. **Çarpışmasız hücreler:** Bulgulara göre OTA verisinin, kontrol trafiğiyle (DAO, REQ,
   keep-alive) aynı paylaşımlı hücrede yarışmaması kritik. OTA verisine ebeveyn başına
   ayrılmış (kontrol trafiğinden bağımsız) Tx hücreleri verilmesi önerilir; gönderici
   tabanlı modun avantajını korurken ebeveyn kapasitesini çocuk sayısıyla ölçekler.
3. **Hiyerarşik zaman kaydırması:** derinlik d'deki düğümün alım hücreleri d+1'deki
   çocuklarının alım hücrelerinden *sonra* gelecek şekilde (ör. slot ofseti = rank'a göre)
   dizilirse sayfa pipeline'ı slotframe içinde birden fazla hop ilerleyebilir.
4. **Kanal ofsetleri**: kardeş linklere farklı kanal ofseti (2..15) → komşu alt ağaçlar
   paralel çalışır.
5. **Yukarı yön için az kaynak:** REQ/DONE için mevcut unicast/common hücreler yeterli.
6. **Normal uygulama trafiği** güncelleme süresince azaltılmalı/ertelenmeli
   (`ota_is_update_active()`).
7. **END'de geri dönüş:** `ota_sched_update_end()` içinde eklenen slotframe/hücreler
   kaldırılır, Orchestra'nın normal slotframe'leri geri yüklenir; EB/keep-alive
   periyotları değiştirildiyse eski değerlere çekilir.
8. Güncelleme modunda EB periyodu kısaltılabilir (geç/yeniden katılan düğümler için) ve
   `TSCH_CONF_MAX_KEEPALIVE_TIMEOUT` düşürülebilir; yoğun veri zaten senkronu tazeler.

### Energest

`ENERGEST_CONF_ON 1` ve `simple-energest` modülü açık: her düğüm dakikada bir CPU/LPM/Radio
Tx/Rx sürelerini basar (`[INFO: Energest ]`). Ayrıca OTA modülü
`ENERGY until-image-ok ...` (imaj doğrulanana kadar) ve `ENERGY update-total ...`
(UPDATE→END) satırlarında güncelleme süresince harcanan süreleri ms olarak verir;
`analyze.py` bunlardan ortalama görev döngüsünü hesaplar.

## Log satırları (özet)

| Satır | Anlamı |
|---|---|
| `UPDATE v=.. size=.. pages=.. crc32=..` | Güncelleme moduna girildi |
| `progress x/180 pages` | 20 sayfada bir ilerleme |
| `STATUS ...` | Güncelleme süresince dakikada bir: sayfa, ebeveyn, RPL rank, yedek kaynak, zaman aşımı, kuyruk |
| `source stalled, trying neighbour ..` | Yedek kaynağa geçildi |
| `[TSCH-WD] dropping packet bound to removed link` | Bekçi, tıkayan bir paketi düşürdü |
| `IMAGE OK v=.. time_ms=..` | İmaj CRC32 doğrulandı |
| `DONE node=..` (BR) | Düğümden tamam raporu |
| `ALL DONE n/49 nodes in .. ms` (BR) | END gönderiliyor |
| `END v=.. image=OK` | Normal moda dönüldü |
| `STATS ...` | rx/dup/crc_err/parity_fix/page_err/timeout/notready/tx sayaçları |
| `ENERGY ...` | Güncelleme süresince Energest farkları |

## Sınırlamalar / 2. aşama notları

* İmaj RAM'de; gerçek donanımda `ota-image.c` içindeki `write/read/prepare` harici flash
  veya CFS (Coffee) ile değiştirilmeli, ardından bootloader ile imaj değişimi.
* Mesaj alanları host byte order'ında (homojen Cooja için yeterli); farklı platformlar
  karışacaksa açık LE paketleme yapılmalı.
* Güvenlik: imza/kimlik doğrulama yok (yukarıya bakın); TSCH link-layer güvenliği
  (`LLSEC802154_CONF_ENABLED`) açılabilir.
* BR beklenen düğüm sayısını derleme anında bilir (`OTA_NODES`); gerçek ağda DONE'lar
  RPL rota tablosundaki düğüm listesiyle karşılaştırılabilir.
