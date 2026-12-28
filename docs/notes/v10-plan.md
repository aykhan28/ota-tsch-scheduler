# v10 tasarım planı (28 Ara 2026)

Kaynak: 28 Ara sabahki sesli görüşme. Aykhan'ın onayladığı özet: "v10, operatörün mod bayrağıyla başlar, varsayılan ek ortak hücre olur. Bağlantısı kötüleşen çift, tekrar gönderime bakıp özel hatta geçer, bunu 31'den haber verir. Trickle ayrı bir parça olarak eklenir. Her parça tek tek kapatılarak denenir, önce de kayıplı kanalda."

Aşağıda **[görüşmede kararlaştı]** ve **[önerim]** ayrı işaretli. Önerilerin hepsi değişebilir.

## 1. Mod bayrağı
- Güncellemeyi başlatan operatör ağı tanıyor; modu o seçiyor, BR bunu ANNOUNCE mesajına koyuyor. Düğüm modu güncellemeyle birlikte öğreniyor. **[görüşmede kararlaştı]**
- Modlar **[önerim]**: 0 = ek ortak hücre (gece en iyi çıkan "addc11" kolu), 1 = v8 gibi bağlantıya özel hücreler, 2 = karışık (ek ortak hücre + kötüleşen bağlantıda özel hatta geçiş). Tam v10 = mod 2.
- Varsayılan mod 0. **[görüşmede kararlaştı]** Düğüm tanımadığı ya da henüz uygulanmamış bir mod alırsa mod 0'ı kullanıyor ve log'a yazıyor. **[önerim]**
- Alan: ANNOUNCE'taki `phase` baytının üst 4 biti (alt 4 bit faz). Mesaj boyu değişmiyor; mod 0'da gönderilen baytlar eskisiyle birebir aynı. Böylece v10 mod 0, gecenin addc11 koluyla bit bit karşılaştırılabiliyor. **[önerim]** Ayrı bir bayt eklemek daha temiz olurdu ama bu karşılaştırmayı bozar.
- Simülasyonda operatörün seçimi BR'nin derleme ayarı: `OTA_ROOT_MODE`.

## 2. Bağlantı bazında özel hatta geçiş (mod 2)
- Kural: bağlantısı kötüleşen ebeveyn-çocuk çifti, tekrar gönderime bakıp özel hatta (v8 hücreleri) geçiyor. **[görüşmede kararlaştı]**
- Ölçüt **[önerim]**: ebeveyn, her çocuğuna giden OTA DATA çerçevelerinin MAC gönderim sayısını 32 çerçevelik pencerelerle (yaklaşık 2 sayfa) topluyor. Pencerenin ortalaması çerçeve başına 1,5 gönderimin üstündeyse özel hatta geçiyor. Eşik ilk tahmin; kayıplı kanalda ayarlanacak.
- Geri dönüş **[önerim, 28 Ara 07:10 değişti]**: varsayılan olarak geçiş güncelleme bitene kadar tek yönlü. Sebep: özel hatta tekrar gönderim düşeceği için geri dönüş kuralı bağlantıyı gidip geldirebilir. Geri dönüş kodda var ama kapalı (OTA_V10_CONF_SWITCH_BACK; 4 pencere boyunca 1,2'nin altı). Ayrı kol olarak denenebilir.
- Neden ETX değil **[önerim, gerekçe]**:
  - Contiki'nin ETX'i yavaş değişen bir ortalama; ACK gelmeyince de birden sıçrıyor (seed 19'da ETX=12 sıçraması rank kilidine yol açmıştı, LOG bölüm 7).
  - ETX bütün trafikten (keep-alive, DIO, başka hücreler) hesaplanıyor; bize lazım olan, OTA verisinin o bağlantıda şu an ne kadar zorlandığı.
  - ETX RPL'nin ebeveyn seçimini de belirliyor; zamanlayıcıyı ona bağlamak iki denetimi birbirine karıştırır.
  - Not: paylaşımlı hücrede tekrarın bir kısmı çarpışmadan gelir, yalnız zayıf bağlantıdan değil. Özel hücre çarpışmayı da çözdüğü için bunu sorun saymıyorum.
- Haber verme: ebeveyn çocuğa 31'lik ortak hücreden haber veriyor. **[görüşmede kararlaştı]** Ayrıntı **[önerim, 28 Ara 07:10 değişti]**: ebeveyn küçük bir LINKMODE mesajı gönderiyor (ayrı UDP portu, ayrı bir Orchestra kuralıyla 31'lik hücreye bağlanıyor). Çocuk ebeveyninin özel hücrelerini dinlemeye başlıyor ve cevap veriyor; ebeveyn cevabı alınca o çocuğun verisini özel hücrelere koyuyor. Çocuk ek ortak hücreleri de dinlemeye devam ettiği için arada veri kaybolmuyor; bu yüzden ilk plandaki "aynı ASN'de geç" kuralına gerek kalmadı. Cevap gelmezse 8 s arayla en çok 5 deneme, sonra bağlantı paylaşımlı kalıyor.
- Özel hücreler v8'in hücreleri (ota-sched-tsch.c olduğu gibi kullanılıyor; v10 yalnız hangi bağlantıda açık olacağına karar veriyor). Çocuk RX hücrelerini yalnız ebeveyni geçiş istediyse kuruyor; böylece v8'in boşta dinleme maliyeti yalnız geçen bağlantılarda ödeniyor.
- MAC gönderim sayısı: TSCH her unicast çerçeveden sonra link_stats_packet_sent() çağırıyor; v10 bu çağrıyı bağlayıcıyla sarıyor (--wrap), Contiki çekirdeğine dokunmuyor.

## 3. Trickle
- Trickle ayrı bir parça olarak eklenecek. **[görüşmede kararlaştı]**
- Düzeltme: görüşmede "v9'daki radyo tasarrufunun büyük kısmı Trickle'dan geliyor" dendi. Kayıtlara göre bu doğru değil. v9a'nın tek değişikliği "RX penceresi yalnız sayfa isteği açıkken açık" idi (LOG 33, ~17:48 UTC); tasarruf oradan. ANNOUNCE ise zaten baştan beri Trickle ile yayılıyor (ota.c).
- Bu yüzden "Trickle parçası"nın ne olacağı açık soru. Seçenekler **[önerim]**: (a) Deluge benzeri, Trickle hızında "elimde N sayfa var" duyurusu; NOTREADY ile tekrar tekrar sormayı azaltır. (b) v9a'nın RX penceresini ayrı parça olarak eklemek. 4. adımdan önce Aykhan'a sorulacak.

## 4. Deneme kolları (her parça tek tek kapatılarak)
**[önerim]**, her kol 20 seed:
1. Orchestra, yedek kaynak kapalı (referans)
2. v8 (referans)
3. v10 mod 0: yalnız ek ortak hücre
4. v10 tam: ek ortak hücre + geçiş + Trickle parçası
5. Tam, Trickle parçası kapalı
6. Tam, geçiş kapalı
7. Tam, ek ortak hücre kapalı (yalnız geçiş)
8. Kontrol: v10 mod 1, v8 ile aynı sonucu vermeli (mod 1 uygulanınca)

## 5. Kayıplı kanal
- Önce kayıplı kanalda denenecek. **[görüşmede kararlaştı]**
- Kurulum **[önerim]**: aynı topoloji ve UDGM, yalnız `success_ratio_rx` düşürülüyor. Cooja'da alım olasılığı mesafeyle düşüyor: 1 − (d/50)² × (1 − oran). Oran 0,8 ise 50 m'deki bağlantı %80, 25 m'deki %95. İki düzey: 0,8 ve 0,6. `success_ratio_tx` 1,0 kalıyor (o bütün alıcıları birden etkiler, gerçekçi değil). Bağlantılar böylece kendiliğinden farklı kalitede oluyor; bu, bağlantı bazında geçişi denemek için gerekli.
- Sıra: önce 0,8 düzeyinde bütün kollar, sonra 0,6. Kayıpsız kanaldaki sonuçlar karşılaştırma için kalıyor.

## Sınırlar
Tek topoloji (50 düğüm, 180 KB), Cooja. Kayıplı kanal da bir model; gerçek ağı temsil ettiği iddia edilmeyecek.
