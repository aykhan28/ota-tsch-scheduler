# v10 OTA zamanlayıcısı: dürüst özet

Durum: bütün koşular bitti (30 Ara 2026). Rakamlar `FINAL_TABLE.md` tablosundan (betik: `scripts/final_table.py`) alındı. Bütün sonuçlar Cooja simülasyonu, tek ana topoloji ve UDGM kayıp modeli; gerçek donanımda (testbed) denenmedi.

## 1. v10 nedir
- Firmware güncellemesini başlatan operatör, duyuru (ANNOUNCE) mesajındaki bir bayrakla modu seçer: 0 = Orchestra'nın 31'lik ortak hücresine ek, geçici 11'lik ortak hücre (varsayılan); 1 = v8 (bağlantıya özel hücreler); 2 = karma (tam v10).
- Mod 2'de ebeveyn, bir çocuğa giden OTA çerçevelerinde ortalama MAC gönderim sayısı 32 çerçevelik pencerede 1,5'i aşarsa o bağlantıyı v8'in özel hücrelerine taşır; isteği 31'lik ortak hücreden gönderir. Geçiş tek yönlü.
- Ayrı parçalar: RX penceresi (v9a'dan; özel RX hücreleri yalnız istek açıkken) ve Trickle sayfa duyurusu ("elimde N sayfa var").
- Kod: GitHub `v10` dalı (main'e dokunulmadı).

## 2. Kurulum
Cooja, 1 BR + 49 düğüm (200 m alan), 180 KB imaj, RPL classic varsayılan, Orchestra (sender-based), UDGM 50/100 m. Kayıp: alım olasılığı 1-(d/50)^2·(1-oran), oran 1,0 / 0,8 / 0,6. Dağıtım 300 s'de başlar (aksi yazılmadıkça), sınır 14400 s. Seed: kayıpsız ve 0,8'de 20, 0,6'da 10.

## 3. Ana sonuçlar (tam v10 = mod 2, eşik 1,5)
- Kayıpsız: tam v10 20/20, v8 19/20, Orchestra 18/20. Hız v8 ile aynı düzeyde (medyan 3143 s / 3150 s), radyo v8'den %43 az (19 seed'in hepsinde daha az).
- 0,8: tam v10 20/20, v8 18/20, Orchestra 12/20. Medyan 3739 s / v8 3875 s; radyo v8'den %41 az (18 seed'in hepsinde). Kuyrukta fark büyük: %90 süre 4447 s / v8 10161 s.
- 0,6: ek ortak hücreli bütün v10 kolları 10/10; v8 3/10, Orchestra 0/10.

## 4. Parçalar ne yapıyor (ablasyon)
- Ek ortak hücre: tamamlamayı sağlayan parça. Kapatınca 0,8'de 9/20, 0,6'da 0/10.
- Geçiş: hızı getiren parça. Mod 0'a göre 0,8'de 19/20, 0,6'da 10/10 seed'de daha hızlı; radyo biraz artıyor (0,6'da medyan 371 / 325 s).
- RX penceresi: radyoyu düşüren parça (0,8'de 19/20, 0,6'da 9/10 seed'de daha az).
- Trickle sayfa duyurusu: NOTREADY mesajlarını ~%60 azaltıyor ama yerine duyuru yayını ekliyor; süre ve radyoda kazanç görülmedi (seed'lerde iki yönlü). Tutulup tutulmayacağı Aykhan'ın kararı.
- Geçiş eşiği (0,8, 20 seed): 1,3 / 1,5 / 2,0 / 2,5 hepsi 20/20; 1,5 en dengeli (en kısa ortalama süre, radyo mod 0'a yakın).

## 5. Önemli uyarı: dağıtımın başlama anı
- 0,8'de dağıtım 300 s'de başlarken düğümlerin %13-23'ü henüz ebeveynsiz; OTA olmadan ağ ~1200 s'de kuruluyor. 0,6'da kuruluş ~2400-3000 s.
- 0,8'de 300 s'de takılan koşular 1500 s'de başlatılınca: Orchestra 8/8, v8 2/2 bitti. Yani 0,8 tablosundaki Orchestra ve v8 başarısızlıkları büyük ölçüde deney ayarından.
- 0,6'da 3000 s'de başlatılınca (sınır 17100 s, dağıtıma yine 14100 s kalıyor): v8 6/7 bitti, Orchestra yalnız 2/10. Orchestra'da ağ kurulu olsa da dağıtım başlayınca ebeveynsiz oranı yeniden %10-26'ya çıkıyor. Yani 0,6'da Orchestra'nın sorunu yalnız erken başlangıç değil.
- Ek ortak hücreli v10 kolları her iki başlangıçta da bitiyor (300 s'de ağ kurulmamışken bile).
- Ek hücre kapalı kol: 0,8 geç başlangıçta 8/11; 0,6 geç başlangıçta 3/10.

## 6. Ek hücre kapalı kol ve vazgeçme sonrası bekleme
Ayrı kol, varsayılan kapalı. 0,8'de 300 s başlangıçta 10/20 (beklemesiz 9/20; net fark yok). 1500 s başlangıçta beklemesiz kolun takıldığı 3 seed'in 3'ü bitti. Bekleme süresi (4 pencere) taranmadı.

## 7. Başka topolojiler (0,8, seed 1-10, dağıtım 300 s'de)
- Sık (49 düğüm, 140 m, ortalama 14 komşu): tam v10 ve mod 0 10/10; v8 1/10, Orchestra 0/10. Tam v10 ile mod 0 arasında fark yok (seed'lerin 5'inde biri, 5'inde öteki hızlı; medyan 6470 / 5727 s); geçiş sık ağda kazanç getirmedi.
- Seyrek (49 düğüm, 280 m, ortalama 4 komşu): dört kol da 10/10. Tam v10 v8 kadar hızlı (medyan 3153 / 3138 s), radyosu v8'den az (229 / 328 s); mod 0'dan 10 seed'in 10'unda hızlı.
- Büyük (99 düğüm, 280 m, sınır 21600 s): tam v10 ve mod 0 10/10; v8 2/10, Orchestra 0/10. Tam v10 mod 0'dan 7 seed'de hızlı, 3'ünde yavaş (medyan 5202 / 6112 s), radyosu daha az (298 / 359 s).
- Bu koşular yalnız 300 s başlangıçla; sık ve büyük ağdaki Orchestra ve v8 başarısızlıklarının ne kadarının erken başlangıçtan geldiği kontrol edilmedi.

## 8. Denenmeyenler, sınırlar
- Gerçek donanım (testbed) yok; yalnız Cooja ve UDGM.
- Ana topolojinin tek yerleşimi (yerleşim tohumu 1); diğer topolojilerde de tek yerleşim.
- 0,6 ve topolojilerde 10 seed.
- Geç başlangıç kontrolü yalnız takılan seed'lerde yapıldı; bütün kollar geç başlangıçla baştan koşulmadı.
- Eşik taraması yalnız 0,8'de; bekleme süresi taranmadı.
- Radyo ölçüsü: düğüm başına kendi imajı bitene kadar rx+tx; boşta enerji bu tabloda yok.

## 9. Karar bekleyenler
- Trickle sayfa duyurusu kalsın mı?
- Karşılaştırmalarda dağıtım hangi anda başlasın (300 s mi, ağ kurulduktan sonra mı, ikisi de mi)?
- Vazgeçme sonrası bekleme v10'a eklensin mi (şu an kapalı)?
