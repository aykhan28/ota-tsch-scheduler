# Geçiş eşiği taraması (adım 3, 0,8 kayıplı kanal)

Amaç: geçiş eşiğinin (çerçeve başına ortalama MAC gönderimi; şu an 1,5) hız ve radyoya etkisi. 1,5 zaten var (abl08/full). Yeni: 1,3, 2,0, 2,5 × 20 seed = 60 koşu, kol tanımı "full" ile aynı (mod 2 + RX penceresi + Trickle), yalnız eşik farklı.

Betik: `bash /mnt/project-files/ota-tsch-v10/scripts/run_arm2.sh full-upNNN SEED 0.8 abl08` (NNN = 130, 200, 250). Kuyruk: `bash /mnt/project-files/ota-tsch-v10/scripts/queue2.sh /home/claude/work/QUEUEFILE 4`. Sonuçlar runs/abl08/full-upNNN_sSEED_rx0.8 (abl08'deki diğer kollarla aynı tabloya girer).
Kurulum: PARALLEL_LOSSLESS.md'deki gibi (setup_v10.sh; v10 dalı 1c0613e'de run_arm2.sh'nin istediği her şey var, kod değişmedi).

Önerilen bölüşüm (4 görev × 15 koşu): her görev 5 seed, üç eşik.
- Görev 1: seed 1-5; Görev 2: seed 6-10; Görev 3: seed 11-15; Görev 4: seed 16-20.
Her görev kuyruğu: her seed için `full-up130 S 0.8 abl08`, `full-up200 S 0.8 abl08`, `full-up250 S 0.8 abl08`.
Kayıplı koşular ~15-25 dk (4 paralelde); bir görev ~1,5 saat.
