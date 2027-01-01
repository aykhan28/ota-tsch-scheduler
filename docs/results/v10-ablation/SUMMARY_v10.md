# v10 OTA zamanlayıcısı: dürüst özet (sürüm 2, 1 Ocak 2027)

Durum: bütün koşular bitti. Rakamlar `FINAL_TABLE.md` (betik `scripts/final_table2.py`) ve seed eşlemeli karşılaştırmalar `PAIRED_v2.md` (betik `scripts/paired2.py`) dosyalarından alındı. Bütün sonuçlar Cooja simülasyonu ve UDGM kayıp modeli; gerçek donanımda (testbed) denenmedi.

Sürüm 1'den farkı (Aykhan'ın 31 Aralık kararları):
- Tam v10 artık Trickle sayfa duyurusu kapalı haliyle (kod yerinde, bayrakla açılabilir).
- Topolojilerde iki başlangıç gösteriliyor: 300 s ve ağ kurulduktan sonra.
- Vazgeçme sonrası bekleme kapalı bir bayrak olarak kaldı.

## 1. v10 nedir
- Firmware güncellemesini başlatan operatör, duyuru (ANNOUNCE) mesajındaki bir bayrakla modu seçer: 0 = Orchestra'nın 31'lik ortak hücresine ek, geçici 11'lik ortak hücre (varsayılan); 1 = v8 (bağlantıya özel hücreler); 2 = karma (tam v10).
- Mod 2'de ebeveyn, bir çocuğa giden OTA çerçevelerinde ortalama MAC gönderim sayısı 32 çerçevelik pencerede 1,5'i aşarsa o bağlantıyı v8'in özel hücrelerine taşır; isteği 31'lik ortak hücreden gönderir. Geçiş tek yönlü.
- Tam v10'da RX penceresi (v9a'dan; özel RX hücreleri yalnız istek açıkken) açık. Trickle sayfa duyurusu ve vazgeçme sonrası bekleme kapalı bayraklar.
- Kod: GitHub `v10` dalı (main'e dokunulmadı).

## 2. Kurulum
Cooja, ana topoloji 1 BR + 49 düğüm (200 m alan), 180 KB imaj, RPL classic varsayılan, Orchestra (sender-based), UDGM 50/100 m. Kayıp: alım olasılığı 1-(d/50)^2·(1-oran), oran 1,0 / 0,8 / 0,6. Ana topolojide dağıtım 300 s'de başlar, sınır 14400 s. Seed: kayıpsız ve 0,8'de 20, 0,6'da 10, topolojilerde 10.

## 3. Ana topoloji sonuçları (tam v10 = mod 2, Trickle kapalı, eşik 1,5)
- Kayıpsız: tam v10 20/20, v8 19/20, Orchestra 18/20. Hız v8 ile aynı düzeyde (medyan 3154 s / 3150 s; ortak 19 seed'de 8'e 11), radyo v8'den %43 az (19 seed'in hepsinde daha az).
- 0,8: tam v10 20/20, v8 18/20, Orchestra 12/20. Medyan 3656 s / v8 3875 s (ortak 18 seed'in 15'inde daha hızlı); radyo v8'den %36 az (18'in hepsinde). %90 süre 4369 s / v8 10161 s.
- 0,6: tam v10 ve mod 0 10/10; v8 3/10, Orchestra 0/10. Tam v10 mod 0'dan 10 seed'in 9'unda hızlı (medyan 4732 / 5851 s), ama radyosu daha fazla (398 / 325 s).

## 4. Parçalar ne yapıyor (ablasyon; parça kapatma koşuları Trickle açık tam v10 üzerinde yapıldı)
- Ek ortak hücre: tamamlamayı sağlayan parça. Kapatınca 0,8'de 9/20, 0,6'da 0/10.
- Geçiş: hızı getiren parça. Tam v10 mod 0'dan kayıpsızda 14/20, 0,8'de 20/20, 0,6'da 9/10 seed'de daha hızlı; kayıplı kanalda radyo biraz artıyor.
- RX penceresi: radyoyu düşüren parça (0,8'de 19/20, 0,6'da 9/10 seed'de daha az).
- Trickle sayfa duyurusu: NOTREADY mesajlarını ~%60 azaltıyor. Açıkken medyan radyo %3-7 daha az ama hız biraz kötü; seed'lerde iki yönlü (kayıpsız 12'ye 8, 0,8 12'ye 8, 0,6 5'e 5). Aykhan'ın kararıyla kapatıldı.
- Geçiş eşiği (0,8, 20 seed): 1,3 / 1,5 / 2,0 / 2,5 hepsi 20/20; 1,5 en dengeli.

## 5. Dağıtımın başlama anı
- OTA olmadan ağın kurulma anı (ebeveynsiz düğüm kalmayınca, 2 seed'lik ölçüm): ana topoloji 0,8'de ~1200 s, 0,6'da ~2400-3000 s; seyrek ~1200 s, büyük ~3000 s, sık ~3600-6000 s. 300 s'de başlayan dağıtımda düğümlerin önemli kısmı henüz ebeveynsiz (ör. sık ağda 300 s civarında ~%50-70).
- Ana topoloji, yalnız 300 s'de takılan seed'ler geç başlatıldığında: 0,8'de (1500 s) Orchestra 8/8, v8 2/2 bitti; 0,6'da (3000 s) v8 6/7, Orchestra yalnız 2/10. Ana topolojide bütün kollar geç başlangıçla baştan koşulmadı.
- Ek ortak hücreli v10 kolları her iki başlangıçta da bitiyor.

## 6. Başka topolojiler (0,8, seed 1-10, iki başlangıç)
Geç başlangıç koşularında süre sınırı başlangıç kadar uzatıldı, yani her kola dağıtım için aynı süre kaldı.

| topoloji | başlangıç | Orchestra | v8 | mod 0 | tam v10 |
|---|---|---|---|---|---|
| seyrek (49 düğüm, 280 m) | 300 s | 10/10 | 10/10 | 10/10 | 10/10 |
| seyrek | 1500 s | 10/10 | 10/10 | 10/10 | 10/10 |
| sık (49 düğüm, 140 m) | 300 s | 0/10 | 1/10 | 10/10 | 10/10 |
| sık | 6000 s | 3/10 | 5/10 | 10/10 | 10/10 |
| büyük (99 düğüm, 280 m) | 300 s | 0/10 | 2/10 | 10/10 | 10/10 |
| büyük | 3000 s | 6/10 | 8/10 | 10/10 | 10/10 |

- Geç başlangıç Orchestra ve v8'e yardım ediyor, ama sık ve büyük ağda tam kurtarmıyor. Yani bu ağlardaki başarısızlıkların bir kısmı erken başlangıçtan, bir kısmı başka nedenden. Nedenine bakılmadı.
- Tam v10 ve mod 0 altı durumun hepsinde 10/10.
- Tam v10 mod 0'dan daha hızlı olduğu seed sayısı (300 s / geç başlangıç): seyrek 9/10 ve 10/10, büyük 10/10 ve 9/10, sık 5/10 ve 7/10. Sık ağda 300 s'de fark yok.
- Tam v10 / v8: ikisinin de bittiği her seed'de tam v10'un radyosu daha az (seyrek 10/10 ve 10/10, sık geç başlangıçta 5/5, büyük geç başlangıçta 8/8; büyükte medyan %53 az). Seyrek ağda hız karışık: 300 s'de 6'ya 4 tam v10, 1500 s'de 3'e 7 v8 daha hızlı. Sık ve büyük ağda ortak biten seed'lerin çoğunda tam v10 daha hızlı (sık geç 4'e 1, büyük geç 8'e 0).
- Seyrek ağda geç başlangıçta bütün kollar 300 s'dekinden biraz daha yavaş ve daha çok radyo harcıyor (ör. v8 medyan 3246 / 3138 s, radyo 399 / 328 s). Nedenine bakılmadı.
- Trickle açık ve kapalı tam v10 topolojilerde de yakın: medyan süre Trickle kapalıyken biraz daha kısa (seyrek 3072 / 3153 s, sık 5940 / 6470 s, büyük 4877 / 5202 s), seed'lerde iki yönlü.

## 7. Ek hücre kapalı kol ve vazgeçme sonrası bekleme
Ayrı kol, kapalı bayrak. 0,8'de 300 s başlangıçta 10/20 (beklemesiz 9/20; net fark yok). 1500 s başlangıçta beklemesiz kolun takıldığı 3 seed'in 3'ü bitti. Bekleme süresi (4 pencere) taranmadı.

## 8. Denenmeyenler, sınırlar
- Gerçek donanım (testbed) yok; yalnız Cooja ve UDGM.
- Her topolojide tek yerleşim (yerleşim tohumu 1).
- 0,6 ve topolojilerde 10 seed.
- Ağ kurulma anı yalnız 2 seed'le ölçüldü; geç başlangıç anları buna göre seçildi.
- Ana topolojide geç başlangıç yalnız takılan seed'lerde yapıldı.
- Parça kapatma ve eşik taraması Trickle açık tam v10 üzerinde yapıldı; Trickle kapalı haliyle tekrarlanmadı.
- Eşik taraması yalnız 0,8'de; bekleme süresi taranmadı.
- Radyo ölçüsü: düğüm başına kendi imajı bitene kadar rx+tx; boşta enerji bu tabloda yok.
