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
- Ölçüt **[önerim]**: ebeveyn, her çocuğu için son 2 sayfanın (34 DATA çerçevesi, eşlik dahil) çerçeve başına ortalama MAC gönderim sayısını tutar. 1,5'in üstüne çıkınca özel hatta geçer; 4 sayfa boyunca 1,2'nin altında kalırsa geri döner; her geçişten sonra en az 2 sayfa bekler. Eşikler kayıplı kanalda ayarlanacak.
- Neden ETX değil **[önerim, gerekçe]**:
  - Contiki'nin ETX'i yavaş değişen bir ortalama; ACK gelmeyince de birden sıçrıyor (seed 19'da ETX=12 sıçraması rank kilidine yol açmıştı, LOG bölüm 7).
  - ETX bütün trafikten (keep-alive, DIO, başka hücreler) hesaplanıyor; bize lazım olan, OTA verisinin o bağlantıda şu an ne kadar zorlandığı.
  - ETX RPL'nin ebeveyn seçimini de belirliyor; zamanlayıcıyı ona bağlamak iki denetimi birbirine karıştırır.
  - Not: paylaşımlı hücrede tekrarın bir kısmı çarpışmadan gelir, yalnız zayıf bağlantıdan değil. Özel hücre çarpışmayı da çözdüğü için bunu sorun saymıyorum, ama ölçümde ayrı ayrı sayacağım.
- Haber verme: ebeveyn çocuğa 31'lik ortak hücreden haber veriyor. **[görüşmede kararlaştı]** Ayrıntı **[önerim]**: küçük bir LINKMODE mesajı (çocuk, mod, geçiş ASN'si = şimdi + birkaç slotframe), MAC ACK'li unicast olarak 31'lik ortak hücreye bağlanır. İki taraf aynı ASN'de geçer; v8 hücreleri düğüm kimliklerinden hesaplandığı için başka bilgi gerekmez. ACK gelmezse ebeveyn eski hücrelerde kalır ve tekrar dener.
- MAC gönderim sayısının zamanlayıcıya nasıl ulaşacağı 3. adımda koddan bakılarak seçilecek.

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
