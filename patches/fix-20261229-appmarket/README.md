# Order 2026-12-29 - App Market Honor + Themes/Font aktif lagi (zeroflte)

Device: S6 zeroflte `06157df6085a9c3c`. S4 Mini `0ab4ecf0` tidak disentuh.
Lingkup: restore paket bawaan Honor untuk user 0 di device, uji nyata App Market + Themes + Font,
integrasi ke payload clean-install, rebuild/QA zip. **TIDAK ada flash, TIDAK ada format data.**
Sumber paket = donor yang sama (MagicOS 8.0.0.172 Honor X40 GT ADT-AN00) yang sudah ada di
`/system/priv-app` hasil clean-install 2026-12-27; `build/system.img` TIDAK diubah.
Google tetap off (user 0 kosong, `-u` masih 6 di system read-only).

## Akar masalah

`s6_debloat_once` v1.0 (12-27) menghapus 38 paket untuk user 0, termasuk:

- `com.hihonor.appmarket` (App Market, `/system/priv-app/AppMarket`, versionName 16.0.25.309)
- `com.huawei.appmarket` (HiSpace, `/system/priv-app/HiSpace`, versionName 14.0.1.300)

ThemeManager (`com.huawei.android.thememanager`, `/system/priv-app/HwThemeManager`,
versionName 12.0.11.510) tidak pernah di-uninstall, tetapi Themes/Font butuh App Market/HiSpace
dan izin storage.

## Perubahan live (2026-12-29 17:31-17:46 WIB)

- `cmd package install-existing --user 0 com.hihonor.appmarket` -> installed for user 0
  (`installed=true stopped=false enabled=0`).
- `cmd package install-existing --user 0 com.huawei.appmarket` -> installed for user 0
  (`installed=true stopped=false enabled=0`).
- Izin storage untuk ThemeManager di-ALLOW via dialog `GrantPermissionsActivity`.
- `s6_debloat_once` di device diupdate ke v1.1 (service.sh + module.prop baru; `disable` dan
  `attempts` lama dipertahankan; module tetap self-disabled).

## Bukti nyata (evidence di `evidence/`)

### App Market (`com.hihonor.appmarket`)
- Launch `am start -W -n com.hihonor.appmarket/.module.splash.Splash` -> `Status: ok`,
  LaunchState COLD, TotalTime 1932 ms, masuk `MainActivity` (pid 18437).
- Dialog persetujuan awal ditampilkan (`shot_appmarket.png`), disetujui (`shot_appmarket2.png`),
  back (`shot_appmarket3.png`). Setelah mundur dari ThemeManager, App Market tampil penuh
  (`shot_wall3.png`, `wall_page2_out.txt`): daftar aplikasi nyata (BIGO LIVE-Live Stream,
  Candy Crush Saga, Bear Explore, Car Racing: Mega Ramp, "Today's discoveries") + tombol INSTALL.
- Tidak ada login paksa untuk membuka App Market; halaman listing termuat.
- Filter logcat: tidak ada FATAL EXCEPTION/ANR untuk `com.hihonor.appmarket`.

### Themes (`com.huawei.android.thememanager`)
- Launch `am start -W -n com.huawei.android.thememanager/.PageActivity` -> `Status: ok`,
  COLD, TotalTime 1837 ms; dialog izin storage di-ALLOW; fokus/resumed
  `com.huawei.android.thememanager/.HwThemeManagerActivity`.
- Halaman utama termuat (`shot_theme3.png`): teks "Text styles", "Wallpapers", "Customize",
  "FEATURED THEMES", kartu tema (Highbrow, 2017 happy New Year, Winter Sonata - berbayar
  ¥4.00), tab Featured/Categories/Top/Me.
- Log non-fatal yang terlihat: `HwThemeManager: ItemInfo error:exception locale in getTitle`,
  `ThemeHelper error:getThemeInfoByDescription file not exists`; tidak ada FATAL/ANR.

### Font / Text styles
- `/.font.FontManagerActivity` terbuka (`Status: ok`, WARM 650 ms, fokus+resumed
  `FontManagerActivity`), halaman "Text styles" termuat (`shot_font.png`); daftar online
  berbayar (¥6.00-¥9.00). Tab "Me" menampilkan kartu font lokal "Android"
  (`shot_font_me.png`, `font_me_out.txt`).
- Kartu "Android" -> `LocalFontPreviewActivity` (`shot_font_card.png`): preview "Android" +
  tombol APPLY. APPLY di-tap (`font_apply_out.txt`): kembali ke `FontManagerActivity`, log
  `Typeface: setSystemFontMap SharedMemory` / `Typaface`, `SystemFonts: loadHwSystemFonts`,
  `HwTypeface: update default font` (proses 23486 reload font), tanpa crash.
- Catatan jujur: yang diterapkan adalah font sistem "Android" (reapply, `android_font_family`
  tetap null); font online lain berbayar dan butuh akun/pembelian, tidak dibeli.

### Wallpapers
- Dari halaman utama ThemeManager, tap "Wallpapers" -> `WallPaperManagerActivity`
  (`shot_wall4.png`, `wall_page3_out.txt`): daftar wallpaper gratis termuat
  ("Autumn Lantern BoughFree", "Milk coffee puppyFree", "Heart set on distant horizonsFree",
  "bow loveFree", "Checkered appleFree", "Mint bowFree"; tab Featured/Categories/Top/Me,
  "Live wallpapers").
- Preview "Autumn Lantern Bough" (`shot_wall5.png`): tombol DOWNLOAD. Tap DOWNLOAD diarahkan ke
  login HUAWEI ID (`com.huawei.hwid` HMSKit stub, layar "HUAWEI ID / Log in to access Cloud,
  AppGallery, and more."), lalu dibatalkan (back). **Kesimpulan jujur:** download/terapkan
  wallpaper online butuh login HUAWEI ID; tidak dilakukan (tanpa kredensial).

### Verifikasi state lain
- Google user 0: kosong (`final_verify_state_out.txt`); `-u` masih 6 (system read-only).
- Fingerprint: `settings_fingerprint.xml` 244 B (count=1), tombstone tetap 50, cameraserver
  pid 4230.
- Identitas: `BVL-N49` / `HONOR` / `HONOR`.
- App Market & HiSpace user 0 `installed=true ... enabled=0`; ThemeManager `installed=true`.

## Perubahan payload

- `fix-20261227-cleaninstall/payload/data/adb/modules/s6_debloat_once/service.sh` v1.1:
  `com.hihonor.appmarket` dan `com.huawei.appmarket` dihapus dari `PKGS` (38 -> 36 paket);
  komentar menjelaskan App Market/HiSpace dipertahankan untuk Themes & Font.
  sha256 baru `f61391b3ed0bc27511b7d575e74e77e8ef7dba86891fb79d78c6c721ddd6b53f`
  (lama `41c1ff6a3a431128cb0590496ea95286b69ff04e1637edf191a96387949afb57`).
- `.../s6_debloat_once/module.prop` v1.1 (versionCode 2), description 36 paket + App Market/
  HiSpace kept. sha256 baru `87a7cf8c329f1d27c601117a8e821b4755ed97b5674a15c8811eb547ccbd6c39`
  (lama `fdb1fcc2bd79857b6bbc15b8cb2ebcde757039c18d68696b70b95977be6c7e35`).
- Tidak ada file/modul baru: payload tetap 60 regular file, 21 direktori, 2 symlink, 15 modul.
  `updater-script.fragment` dan `build/updater-script` tidak berubah (path sama).
- Modul tetap self-disable setelah sukses (perilaku v1.0 dipertahankan).

## Build & QA

- `gen_manifest.sh` (Git Bash): `SHA256SUMS_OK 60 files`, `MANIFEST_OK 98 lines`.
  SHA256SUMS `6dbf7586cf22dea087ad08158bad70009699bb633bbe0a92e905663302bf5555`;
  PAYLOAD_MANIFEST `1a3857ca275bf39c14538c54132b470ac6158dd6f56b23fe36ea78e3dbf001a7`;
  updater fragment `cb605b1079eeafbd41852293e36ce7635ba9b2a5fe25d1d3f0bd8877745da51f`;
  build/updater-script `6b69ea5f6a0b9fe1e56c5266f81d9cb40f0a16115eac0ab58c7c81965103bad5`.
- QA offline payload: **44/44 PASS** (`QA_OFFLINE_20261229.json/.md`; tambah check
  `appmarket_keep_pinned`, `debloat_keeps_appmarket_hispace`,
  `appmarket_debloat_backup_matches_old_hashes`, update check inventory/old files).
- QA isi zip: **22/22 PASS** (`QA_ZIP_20261229.json`; tambah check `appmarket_keep_in_zip`).
- Zip final: `D:\magicos8-zeroflte-manifest\MagicOS8-zeroflte-cleaninstall-20261229.zip`
  **4112974450 B**, **92 entri**, sha256 **461d7208df79f7093b7573376f2cd5f061cd763ea880f978a84ed769bfc9c18b**.
  (menggantikan zip Google-remove `d888a5e3...` 4112974378 B / 92 entri).

## Backup & rollback

- Backup file payload lama: `backup/s6_debloat_once/service.sh` dan `module.prop`
  (hash lama di atas, sudah diverifikasi QA).
- Rollback payload: salin balik 2 file dari `backup/s6_debloat_once/` ke
  `fix-20261227-cleaninstall/payload/data/adb/modules/s6_debloat_once/`, lalu jalankan
  `gen_manifest.sh` + QA + rebuild zip.
- Rollback live debloat (bila ingin App Market dihapus lagi untuk user 0):
  `pm uninstall --user 0 com.hihonor.appmarket` dan `pm uninstall --user 0 com.huawei.appmarket`;
  tidak perlu menyentuh `system.img`.
- Rollback module file di device: salin 2 file lama ke
  `/data/adb/modules/s6_debloat_once/` (owner 0:0, service.sh 0755, module.prop 0644,
  label `u:object_r:adb_data_file:s0`); `disable` dan `attempts` tetap.
- Tidak ada perubahan `CHECKPOINT_HISTORY.md`, `MagicOS8-zeroflte-TEST1.zip`, `build/system.img`,
  `build/boot.img`, `build/system_final_20261227.img.gz`, `CHECKPOINT.md.bak-*`.

## Cleanup

Script temp di `/data/local/tmp` (probe/launch/theme/font/wall/ui_*.xml/appmarket_backup) sudah
dihapus; screenshot device dihapus setelah di-pull ke `evidence/`. Tidak ada nilai GSF ID /
kredensial di dokumen/evidence.
