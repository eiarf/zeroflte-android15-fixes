# Order 2026-12-29 16:57 WIB - hapus Google (GMS/GSF/Play Store/NikGApps) dari S6 zeroflte

Device: S6 zeroflte `06157df6085a9c3c`. S4 Mini `0ab4ecf0` tidak disentuh.
Lingkup: live device + payload clean-install. **TIDAK ada flash, TIDAK ada format data.**
Akar masalah: `build/system.img` (9.42 GB, FROZEN) masih memuat APK system Google; solusi
tidak mengubah `system.img`, tetapi menghapus paket Google untuk user 0 dan menonaktifkan
otomatis lewat modul payload `s6_google_off` pada clean install.

## Status live (2026-12-29 17:06-17:2x WIB)

- Semua 6 paket Google/NikGApps di-uninstall untuk `--user 0` (semua `Success`):
  `com.google.android.gms`, `com.android.vending`, `com.google.android.gsf`,
  `com.google.android.syncadapters.contacts`, `com.google.android.syncadapters.calendar`,
  `com.nikgapps.overlay.gmscore`.
- `pm list packages --user 0 | grep -E 'google|vending|nikgapps'` -> kosong.
  `pm list packages -u` masih menampilkan 6 (base system di partisi read-only, belum
  terpasang untuk user 0).
- Proses Google aktif: 0 (`google_no_proc`); sebelumnya 3 proses (gms 114 MB, gservices 57 MB,
  gapps 57 MB RSS).
- Akun: sebelum `Accounts: 1`, sesudah `Accounts: 0` (akun Google boleh hilang; data akun/
  kredensial TIDAK di-backup sesuai aturan).
- Modul yang dicabut dari device + payload: `s6_login_fix`, `s6_playprotect_info`,
  `data/adb/PLAY_PROTECT_README.txt` (dipindah ke
  `/data/local/tmp/removed_google_modules_20261229/`; salinan di repo
  `fix-20261229-google-remove/backup/payload_removed/`).
- Modul baru terpasang live & payload: `s6_google_off` v1.0 (one-shot first boot, self-disable
  setelah sukses; live log `OK attempt=1; disabling module`) dan `s6_kernel_tune` v1.2
  (big max 2000000 + VM swappiness 60).
- Tidak disentuh: `settings_fingerprint.xml` (244 B, mtime 12:20, count=1), enrollment state,
  HAL fingerprint pid 4283, kamera provider/service, touch, SIM/RIL, partisi protected.

## Backup (di folder ini)

| Path | Isi | Ukuran / sha256 |
|---|---|---|
| `backup/google_apk_backup_20261229.tar` | APK update `/data/app/*/com.google.android.gms-*` dan `*/com.android.vending-*` (APK saja; tanpa data/akun/kredensial) | 518135808 B; sha256 `5332710b9998ddd4f81b6135a8cbdc0b1f2b0265ae338070e35f81a2ab9d36f8` |
| `backup/state_before/pkgs_all.txt`, `pkgs_enabled.txt`, `pkgs_disabled.txt` | daftar paket Google sebelum perubahan (6 enabled, 0 disabled) | 225 B / 225 B / 0 B |
| `backup/state_before/pkg_details.txt` | path system/update, versionName, codePath, firstInstall/lastUpdate, flags per paket | 6486 B |
| `backup/state_before/account_before.txt` | `account_count=1` (hanya jumlah, tanpa nama/email) | 16 B |
| `backup/payload_removed/` | `s6_login_fix/` (4 file), `s6_playprotect_info/` (2 file), `PLAY_PROTECT_README.txt` | dari payload 16:45 |
| `evidence/` | 4 JSON ukur before/after + `summarize_measure.py` + `final_verify_after_google_remove.txt` | - |

## Rollback

### A. Kembalikan Google (user 0)

1. Pastikan modul tidak menghapus lagi: modul sudah self-disable
   (`/data/adb/modules/s6_google_off/disable` ada). Jika belum, `touch` file itu.
2. Reinstall balik APK system untuk user 0 (paling cepat, tanpa kredensial):
   `su 0 sh /data/adb/modules/s6_google_off/restore.sh`
   atau manual per paket:
   `cmd package install-existing --user 0 <pkg>` untuk 6 paket di atas, lalu
   `pm enable --user 0 <pkg>` bila perlu.
3. Opsional kembali ke versi update (GMS 26.49.34 / Play 55.1.15): ekstrak
   `backup/google_apk_backup_20261229.tar` lalu `adb install -r -d <base.apk>` (atau salin ke
   `/data/app` dengan owner/mode/label benar + reboot). Versi system tetap ada di
   `system.img` yang tidak diubah.
4. Jika ingin modul login/Play Protect kembali: salin
   `backup/payload_removed/modules/s6_login_fix` dan `s6_playprotect_info` ke
   `/data/adb/modules/` (+ `PLAY_PROTECT_README.txt` ke `/data/adb/`), owner root:root,
   mode `.prop` 0644, `.sh` 0755, dex 0644, label `u:object_r:adb_data_file:s0`, lalu reboot.
   Catatan: zip clean-install yang baru akan `delete()` modul itu saat flash.
5. Akun Google perlu ditambahkan manual (tidak ada backup data akun/token).
6. Cek pasca rollback: `pm list packages --user 0 | grep google`, proses GMS/GSF/Play hidup,
   `dumpsys account`.

### B. Kembalikan tuning (CPU/VM)

- `su 0 sh /data/adb/modules/s6_kernel_tune/restore.sh` membaca
  `/data/local/tmp/s6_kernel_tune_before.txt` (berisi stok: swappiness 100, vfs_cache_pressure
  100, min_free_kbytes 32768, extra_free_kbytes 61440, dirty_ratio 25, dirty_background_ratio 5,
  cpu0 400000-1500000, cpu4 800000-2400000, hispeed 1104000/1400000, timer_rate 20000,
  scheduler cfq, read_ahead 256) dan menulis ulang nilainya.
- `touch /data/adb/modules/s6_kernel_tune/disable` bila tidak ingin modul auto-run saat boot.
- Uninstall modul: `rm -rf /data/adb/modules/s6_kernel_tune` (backup file tetap di
  `/data/local/tmp/s6_kernel_tune_before.txt`).

### C. Rollback payload clean-install

- Backup payload lama (sebelum order ini) ada di
  `fix-20261229-google-remove/backup/payload_removed/`; payload versi 16:45 masih bisa
  direkonstruksi dengan menyalin balik `s6_login_fix`, `s6_playprotect_info`,
  `PLAY_PROTECT_README.txt` dan menghapus `s6_google_off`, `s6_kernel_tune` (atau pakai
  `git`/backup payload lain bila ada).

## Ukur sebelum / sesudah

Semua angka dari JSON `evidence/*.json` (timestamps 17:02-17:11 WIB, boot_id
`bfe56cff-734d-4ac0-b19e-11d52c5d9c33`, tanpa reboot; live final verify ~17:2x).

| Metrik | Baseline sebelum (17:02) | Setelah Google dihapus (17:07) | Setelah tune swappiness 60 (17:11) |
|---|---|---|---|
| Proses Google aktif | 3 (gms 114, gservices 57, gapps 57 MB RSS) | 0 | 0 |
| MemAvailable | 886384 kB (885044 pre-scroll) | 866636 kB (863740 pre-scroll) | 642832 kB (662596 pre-scroll; final verify 901680 kB) |
| SwapFree / swap used | 1396824 / ~700 MB | 1592044 / ~505 MB | 1567708 / ~529 MB (final 1579180 / ~517 MB) |
| zram0 used (orig data) | 605597696 B (~578 MiB) | 406188032 B (~387 MiB) | 435609600 B (~415 MiB; final 421265408 B) |
| vm.swappiness | 100 | 100 | 60 |
| CPU max | cpu0 1500000 / cpu4 2000000 | sama | sama (cpu4 max 2000000; drift saat boost bisa 2400000) |
| LMK target | `0:0,23040:100,27648:200,32256:250,55296:900,80640:950` | sama | sama |
| Scroll frames / jank modern | 664 / 9 (1.36%) | 687 / 4 (0.58%) | 689 / 2 (0.29%) |
| Scroll legacy jank | 57 (8.58%) | 92 (13.39%) | 126 (18.29%) |
| Scroll p50 / p90 / p99 | 15 / 22 / 40 ms | 21 / 24 / 38 ms | 21 / 25 / 34 ms |
| Scroll duration | 11.45 s | 11.36 s | 11.35 s |
| Scroll MemAvailable before->after | 885044 -> 508484 kB | 863740 -> 632808 kB | 662596 -> 601388 kB |

Catatan jujur: p50 baseline 15 ms lebih rendah dari sesudah (21 ms); legacy jank naik;
yang membaik jelas: proses Google hilang, swap/zram used turun ~170-190 MB, scroll modern
jank 1.36% -> 0.29% (final), p99 40 -> 34 ms, MemAvailable pasca-scroll 508 MB -> 601 MB.
Angka MemAvailable antar titik dipengaruhi cache dan aktivitas; final verify 901 MB.

## Fungsi wajib (kamera/touch/fingerprint)

- Kamera sebelum (17:02:49-17:03:16): `IMG_20261229_170318.jpg` 791289 B, 3264x1836,
  std 7.04, sharpness 3.264, green 0.0, verdict PASS; tombstone 50.
- Kamera sesudah (17:07:58-17:08:24): `IMG_20261229_170826_1.jpg` 794309 B, 3264x1836,
  std 6.92, sharpness 3.271, green 0.0, verdict PASS; tombstone tetap 50 (terakhir
  `tombstone_24`); cameraserver pid 4230 stabil; provider pid 9823; 2 camera devices,
  keduanya closed setelah app ditutup normal (tanpa restart manual).
- Fingerprint: `settings_fingerprint.xml` 244 B, mtime 12:20, `fp_count=1`; HAL
  `vendor.samsung.hardware.biometrics.fingerprint@3.0-service` pid 4283 hidup; tidak ada
  perubahan modul fingerprint (`s6_fp_sigfix` tetap aktif; `s6_fp_hal_fix` tetap disabled).
- Touch: device `sec_touchscreen` + `sec_touchkey` ada; swipe Settings 8x pada scroll test
  berjalan responsif (foreground `com.android.settings/HWSettings`), tanpa freeze.
- Identitas: `model=BVL-N49 brand=HONOR man=HONOR`,
  fingerprint `HONOR/BVL-N49/HNBVL:14/HONORBVL-N49/8.0.0.200C185E2R2P2:user/release-keys`
  (spoof BVL-N49 tetap).
- Storage: `/storage/emulated/0` mount sdcardfs normal.

## Modul payload baru

- `s6_google_off` v1.0 (`module.prop` sha `6d72922d...`, `service.sh` `27c91afb...`,
  `restore.sh` `032a29ba...`): one-shot saat boot, tunggu `sys.boot_completed=1`,
  `pm uninstall --user 0` semua paket Google/NikGApps (termasuk extra dari
  `pm list packages -u`), verifikasi tidak tersisa, self-disable setelah sukses
  (`attempts` + `disable`), log `/data/local/tmp/s6_google_off.log`. Tidak menyentuh
  fingerprint/akun/kamera. Tidak mengubah `system.img`.
- `s6_kernel_tune` v1.2 (`module.prop` `6b92e057...`, `service.sh` `58e4ceee...`,
  `restore.sh` `5a6cff84...`): CPU v1.1 minimal (big max 2000000, hispeed/timer/read_ahead
  stok) + VM `swappiness 60`; backup otomatis `/data/local/tmp/s6_kernel_tune_before.txt`,
  log `/data/local/tmp/s6_kernel_tune.log`, restore.sh.
