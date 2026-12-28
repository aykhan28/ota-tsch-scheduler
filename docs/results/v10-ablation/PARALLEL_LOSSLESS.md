# Kayıpsız kanal, paralel koşular (28 Ara 2026)

## Kod
- Repo: github.com/aykhan28/ota-tsch-scheduler, dal **v10** (main'e dokunulmadı). Son commit: bu dosyanın altındaki "Dal" satırına bak.
- Simülasyon kurulumu öncekiyle aynı: ota-sim/ota-sim.csc, 1 BR + 49 düğüm, 180 KB imaj, RPL classic varsayılan ayar, Contiki-NG 735e87c, Cooja fabff3e, OpenJDK 25, 14400 s sınırı, ALL DONE'dan 1800 s sonra dur kuralı (END eksikse). Kayıpsız kanal = UDGM success_ratio_rx 1.0 (csc'nin kendi değeri).

## Yeni makinede kurulum (her görev kendi makinesinde)
1. `bash /mnt/project-files/ota-tsch-v10/scripts/setup_v10.sh > /home/claude/work/setup.out 2>&1` (~10 dk). /mnt/project-files noexec: betikleri hep `bash` ile çalıştır.
   - OpenJDK 25 kurar (Aykhan 26 Ara'da bu proje için onayladı), Contiki-NG 735e87c + Cooja fabff3e'yi klonlayıp derler, repoyu v10 dalıyla /home/claude/aykhan28/ota-tsch-scheduler'a klonlar.
   - Gradle Maven'dan 429 alırsa: biraz bekleyip yeniden dene (--max-workers=1 zaten var).
2. Kontrol: `bash /mnt/project-files/ota-tsch-v10/scripts/run_arm.sh m0 4 1.0 llcheck` → ALL DONE 3863402 ms olmalı (gece addc11 ile birebir). Tutmazsa durup bildir.

## Koşu
- Tek koşu: `bash /mnt/project-files/ota-tsch-v10/scripts/run_arm.sh ARM SEED 1.0 ll` → sonuç `/mnt/project-files/ota-tsch-v10/runs/ll/ARM_sSEED_rx1.0/` (run_meta.txt, summary.txt, nodes.csv, make_vars.txt, COOJA.testlog.gz).
- Kuyruk: her satır `ARM SEED 1.0 ll` olan bir dosya yaz, `bash /mnt/project-files/ota-tsch-v10/scripts/queue.sh /home/claude/work/QUEUEFILE 4` (4 çekirdek, 4 paralel Cooja; bitmiş koşuyu atlar, makine durursa aynı komutla devam).
- Kayıpsız koşu ~10-12 dk duvar saati (4 paralelde).
- **run_arm.sh ve queue.sh'yi düzenleme**: ana görevin kuyruğu bu dosyaları çalışırken okuyor; bash dosyayı parça parça okuduğu için değişiklik koşan işleri bozar.

### Kollar ve derleme bayrakları (run_arm.sh içinde)
| kol | derleme |
|---|---|
| base | OTA_SCHED_TSCH=0 OTA_SCHED_V10=0, OTA_DEFAULT_CONF_ALT_SOURCE=0 (Orchestra, yedek kapalı) |
| v8 | v10 mod 1 (OTA_ROOT_MODE=1) |
| m0 | v10 mod 0 |
| full | mod 2 + OTA_V10_RXW=1 + OTA_V10_HAVE=1 |
| full-have | full, HAVE=0 |
| full-rxw | full, RXW=0 |
| full-switch | mod 0 + HAVE=1 |
| full-extra | full, OTA_V10_EXTRA=0 |

## Hangi kollar yeniden koşulmalı
Gece sonuçları aynı kurulumla birebir karşılaştırılabilen kollar (yeniden koşmaya gerek yok):
- **m0** = gece "ek ortak hücre 11" kolu (interventions/addc11, 20 seed). v10 mod 0 seed 4, 14, 19'da birebir aynı ALL DONE ve nodes.csv verdi; v10 dalının son ota.c'siyle seed 4'te yine birebir.
- **v8** = repo v8, varsayılan RPL (ota-tsch-seeds/runs/ota_s1..20). v10 mod 1 seed 4'te birebir aynı (3149742 ms, radyo 310 s).
- **base**: gece "Orchestra, yedek kapalı, varsayılan RPL" (ota-tsch-seeds/baseline-no-fallback-default/runs, 20 seed). v10 dalından derlenen base ile birebirliği **kontrol edilmedi**; 2 seed (4 ve 14) kontrol koşusu öneriyorum, aynıysa gece sonuçları kullanılır.
- Not: gece base ve v8 koşularında "1800 s sonra dur" kuralı yoktu; ALL DONE ve "imaj bitene kadar radyo" ölçüsünü etkilemiyor.

Yeniden koşulması gerekenler (kayıpsızda hiç koşulmadı): **full, full-have, full-rxw, full-switch, full-extra** × 20 seed = 100 koşu, + base kontrolü 2 koşu.

### Önerilen bölüşüm (4 görev, her biri 5 seed × 5 kol = 25 koşu)
- Görev 1: seed 1-5 (+ base 4)
- Görev 2: seed 6-10
- Görev 3: seed 11-15 (+ base 14)
- Görev 4: seed 16-20
Her görevin kuyruğu: her seed için `full full-have full-rxw full-switch full-extra` satırları, TAG `ll`.

## Tablo
`timeout 900 python3 -I /mnt/project-files/ota-tsch-v10/scripts/ablation_table.py ll 1.0` (base/v8/m0 sütunları için gece dosyalarını ayrıca eklemek gerekir; betik yalnız runs/ll okur). Ana görev birleştirmeyi yapar.
