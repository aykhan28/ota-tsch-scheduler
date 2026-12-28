# v10 adım 3 kontrolü: bağlantı bazında özel hatta geçiş (28 Ara 2026)

Kod: yerel v10 dalı. Mod 1 = v8 (ota-sched-tsch.c olduğu gibi, v10 içinden), mod 2 = ek ortak hücre + tekrar gönderime bakan bağlantı bazında geçiş (32 DATA çerçevelik pencerede çerçeve başına ortalama MAC gönderimi 1,5'i aşarsa; tek yönlü). Kurulum adım 1 ile aynı. Kayıplı kanal: UDGM success_ratio_rx 0,8 (diğer her şey aynı). Çıktılar: runs/s3, runs/s3b. Radyo = düğüm başına kendi imajı bitene kadar rx+tx ortalaması (until_ok.py).

## Eşdeğerlik (kayıpsız, seed 4)
| koşu | ALL DONE | radyo | karşılaştırma |
|---|---|---|---|
| v10 mod 0 | 3863402 ms | 166 s | gece addc11 ile birebir (yeni kural sırasıyla da) |
| v10 mod 1 | 3149742 ms | 310 s | v8 (runs/ota_s4) ile birebir; log yalnız OTA-SCHED satırları ve son "Test ended" satırında farklı |

Not: bu iki eşdeğerlik koşusu NACK eklenmeden önceki derlemeyle yapıldı; NACK yalnız mod 2'nin LINKMODE mesajlarını değiştiriyor, mod 0 ve 1'de bu mesajlar hiç gönderilmiyor.

## Mod 2 (tek seed'lik denemeler, istatistik değil)
| koşu | 49/49 | ALL DONE | radyo | geçen bağlantı |
|---|---|---|---|---|
| kayıpsız, seed 4 (ilk sürüm) | evet | 3878 s | 160 s | 5 (2 istek cevapsız) |
| kayıpsız, seed 4 (NACK eklendikten sonra) | evet | 3122 s | 150 s | 3 (4 istek "artık çocuğum değil" ile düştü) |
| kayıpsız, seed 14 (ilk sürüm) | evet | 3319 s | 187 s | 4 |
| kayıplı 0,8, seed 4 | evet | 3191 s | 276 s | 40 (46 istek, 6 NACK) |

Kayıplı 0,8, seed 4'te üç mod:
| mod | ALL DONE | radyo |
|---|---|---|
| 0 (ek ortak hücre) | 4077 s | 208 s |
| 1 (v8) | 3054 s | 322 s |
| 2 (karışık) | 3191 s | 276 s |

Gözlemler:
- Kayıpsız kanalda mod 2 az bağlantı geçiriyor (3-5), sonuç mod 0'a yakın. Seed 4'te iki mod 2 sürümü arasındaki 756 s'lik fark, tek seed'in ne kadar oynak olduğunu gösteriyor; bu tablolardan hız sonucu çıkarılamaz.
- Kayıplı kanalda (tek seed) mod 2 v8'e yakın hızda, v8'den %14 az, mod 0'dan %33 fazla radyo harcıyor. 1,5 eşiğiyle bağlantıların çoğu (40) geçiyor; geçişteki ortalama gönderim medyanı 1,65. Eşik bu kanalda düşük olabilir; 20 seed ve eşik taraması olmadan karar verilemez.
- İlk sürümde 2 istek ve seed 14'te 5 istek cevapsız kalmıştı: ebeveyn, artık başka ebeveyne geçmiş eski çocuğuna istek gönderiyordu. Çocuk artık "ebeveynim değilsin" (NACK) diyor, ebeveyn bağlantıyı bırakıyor. Sonraki koşularda cevapsız istek 0.
- Kontrol edilmeyen: 20 seed, kayıplı 0,6, geri dönüş kuralı, eşik taraması, Trickle parçası.
