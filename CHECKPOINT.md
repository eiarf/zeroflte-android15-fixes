# CHECKPOINT — zeroflte / Galaxy S6 Flat SM-G920F/I (Evolution X 17 `cnb` / Android 17) [HOT_STATE]
```yaml
UPDATED: "2026-12-13 19:35 WIB"
PHASE: 5   # ON DEVICE: rebuild 4 flashed 2026-12-13 19:28 (her order via custom rom chat 19:20, no wipe), booted 19:29 Enforcing, 0 crash. Server rental ENDED 2026-12-12 21:49 WIB: no fix builds until she orders one.
ACTIVE_ROLE: "BUILDER"   # ARCHITECT wrote 0044; BUILDER built kernel + bootimage
CURRENT_GOLDEN_ANCHOR: "rising17-zeroflte-261206-1255 (RisingOS 9). EvoX rebuild 4 on device since 2026-12-13 19:28 (SYSTEM r4 + BOOT 0044 readback ef54549b); not golden (no romstab/R27)."
KERNEL: "Linux 6.6.144-4k, eiarf/SM_G92X lineage-22.2-android15-6.6 + patches/kernel 0001..0044 + SukiSU-Nova (device runs 0001..0044)"
SELINUX: "Enforcing (golden and EvoX rebuild 2 on device)"
BUILD_TYPE: "user (as golden; user not asked)"
SIGNING: "test-keys (as golden)"
PARTITION_LAYOUT: "A-only, Legacy Static (no super), AVB/vbmeta N/A, /data f2fs (ext4 fallback) with no fileencryption flag in fstab, /metadata on CACHE"
PARTITION_CAPS_BYTES: { system: 3879731200, boot: 29360128, vendor: 0, recovery: 35651584, cache: 209715200 }
LAST_ARTIFACTS:   # hashes re-verified on laptop + server 16:05 WIB
  ota_zip: { file: "RisingOS-9-261206-1255-VANILLA-COMMUNITY-zeroflte-ota.zip", bytes: 1484695016, sha256: "c6e803453cec5a26feb507d37c5c5a104c5ad503b22e2abe31d87045b4576174" }
  boot_img: { file: "boot_261206-1255.img", bytes: 26269712, sha256: "72ebba3b894fbeb167e7bc8624c55cc49e960b19daf60e76150ba5d0e3d74224" }
  evox_ota_zip_r4: { file: "EvolutionX-17.0-20261211-zeroflte-12.5-Unofficial.zip", note: "FLASHED 2026-12-13 19:28 no wipe, booted Enforcing 0 crash; Google app in /system; HER unit only; zip also left at /sdcard/r4_evox17.zip", bytes: 1819056339, sha256: "d86101e9685a898b529e2463ed80f5399cab29326c1a09dc682106af24fa3250" }
  evox_boot_img: { bytes: 26269712, sha256: "c2508193a5de58e9f75faa4376a99f34f471c531ba1e726bb9a546c17a24cb46", note: "boot INSIDE rebuild 2 zip = WITHOUT 0044. Reflashing rebuild 2 brings the FP bug back; r3/r4 zips carry 0044." }
  evox_boot_kfix0044: { file: "boot_kfix0044_20261210.img", bytes: 26269712, sha256: "ef54549b75e528e1b39da29b1a8b5fce17e4db4741acf595bd70caff12d0b1f8", note: "ON DEVICE; readback re-verified 2026-12-13 19:32 after r4 flash" }
CRITICAL_DO_NOT_DO:
  - "NEVER flash a build-generated recovery image (recovery_261206-0925.img stuck at Samsung logo). Keep TWRP_3.7.0-9-2-fakeman_zeroflte.img sha256=9e809b78c108d19fc5b3ea12768904c761af5af8166f8bdee2c8399dad652591"
  - "NEVER touch EFS, CPEFS, sboot/bootloader, param, persist [R21]. OTA must flash SYSTEM and BOOT only."
  - "NO repartition / PIT flash: user only asked about it (2026-12-09 21:41); not approved, no procedure audited."
  - "Flash order for r4 used 2026-12-13 19:28. Any further flash needs a new order from her. She is tired (19:28): record issues, no fix work until her signal."
  - "Do not re-add ViPER or Dolby (user decision 2026-12-09)."
  - "No 20-min deep-sleep delay / wakelock workaround [R26]."
  - "Server rental ENDED 2026-12-12 21:49 WIB. No build machine; a fix needs a new server + her order."
```
USER_ORDER (2026-12-09 22:12): run to a finished ROM zip without asking; fix build errors per guideline; every fix = patch in `patches/` wired in `apply_patches.sh` (or bundle edit) + a line in section 3, synced to all copies. Flash/repartition excluded.
USER_SCOPE (2026-12-09): EvoX 17 from `eiarf/zeroflte-android15-fixes` `rising-17`, same condition as golden, GApps, SukiSU-Nova kept, ViPER + Dolby removed, no camera/idle regressions.
BUNDLE: git branch `evox-17` on GitHub (base 8419a93). Copies: laptop `D:\evox17-zeroflte-manifest\`, Muse. CHECKPOINT.md identical in both (sha256); server copy gone with the rental. Old: `CHECKPOINT_HISTORY.md` (grep only).

## 1. GOLDEN_ROLLBACK_ANCHORS
| Anchor_ID | Date | Git_Tag / Commit | Patches | Boot_SHA256 | OTA_SHA256 | Rollback_Cmd / Notes |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `v19-codec-sleep-fix-0043` | 2026-12-06 | `rising17-zeroflte-261206-1255` / `8419a93` | `0001..0043` | `72ebba3b894f` | `c6e803453cec` | RisingOS 9 Vanilla, user, Enforcing. `git checkout rising17-zeroflte-261206-1255`; flash OTA in TWRP (SYSTEM+BOOT only) |

## 2. DO_NOT_BREAK_LIST (golden 261206-1255). On EvoX: boot/Enforcing/launcher (logs), both cameras + FP after sleep + face enrol (user) OK; rest only adb state checks
| Subsystem | Status | Active_Patches / Config | Verified_Metric (golden 261206-1255) |
| :--- | :--- | :--- | :--- |
| Display & Touch | OK on golden | `s6_kms_hwcomposer` + minigbm (`external/minigbm 0001,0002`), composer 2.1 (`hardware/interfaces 0001`), kernel `0002,0016,0027`, blur off | 1440x2560 @ 60 Hz, panel S6E3HA2 |
| Audio & 3.5mm Jack | OK on golden | `zero-wm1840`, kernel `0004,0018,0041,0043`; Dolby effect (ID 11) REMOVED for EvoX | 48 kHz PCM16; 3/3 deep-sleep with headset, 0 madera IRQ storm, no `out_write` I/O error |
| Power / Thermal / Deep-Sleep | OK on golden | kernel `0006,0013,0020..0024,0030..0032,0034,0037..0040,0042`, clean `init.power.rc`, zram 2047 MiB lz4, ASV0 rails, `opp-suspend` | `[R27]` 20/20 deep-sleep, 0 PMIC WRSTBI reboot; 75 C idle/audio, 80-87 C TikTok |
| Camera & Video Codec | OK on golden | HW FIMC-IS ISP + SoftISP + ak7375 AF (`0005,0010,0029`), MFC v9 (`0014,0025,0035`), `v4l2_codec2 0001`, VP9 on SW decoder | 2 camera devices (rear s5c73c2/S5K2P2, front s5k4e6); HW AVC/HEVC/VP8 |
| Wi-Fi / BT / GNSS / RIL / FP | OK on golden | kernel `0015,0017,0023,0033,0026,0022,0011`, `hardware/samsung 0001`, `hardware/samsung_slsi/nfc 0001`, IR, bypass charging | BT crashed 0 times; 12 sensors; HAL deaths 0 |
| UX / SetupWizard / Fonts / Root | CHANGES on EvoX | SukiSU-Nova (kernel `0001`, `local_repos/sukisu_nova_kernel`, `SukiSU.apk`); EvoX GApps pico slim replaces Vanilla setup | golden: SukiSU v4.1.0, 204 fonts. EvoX: SukiSU manager v3.0.0 adb-installed, su = uid 0 |

## 3. ACTIVE_PATCH_INDEX
Kernel `patches/kernel/` (44 files; 0001..0043 byte-identical to golden; applied by `scripts/build_kernel_linux.sh`):
| ID | Scope | 1-Line_Purpose |
| :--- | :--- | :--- |
| `0001` | root | SukiSU-Nova config |
| `0002,0016,0027` | DRM | probe defer; DECON/panel sleep order; vblank wait |
| `0003` | DMA | pl330 tasklet guard |
| `0004,0018,0041,0043` | audio | jack clamp; i2s suspend order/guard; i2s devlink; codec_reset kept in sleep |
| `0005,0010,0029` | camera | s5c73c2 cold boot; 30 fps; HW FIMC-IS ISP + OTF |
| `0006,0020` | wdt | WTCON=0 on suspend; restore in `.complete()` |
| `0007,0012,0028` | perf/debug | cmdline/LTO/zram; `slub_debug=FZP,kmalloc-16`; schedutil + TEO |
| `0008,0019,0038..0040` | thermal | trips, panfrost devfreq, TMU triminfo, ASV + hysteresis |
| `0009,0025,0036` | GPU | panfrost shrinker guard; GPU min voltage; L1/L2 flush |
| `0011`, `0044` | FP | vfs7xxx secure TZ driver; **0044 (EvoX, 2026-12-10)** restore sensor LDO in pm_resume (as tw70-stock) |
| `0013,0031,0034,0037,0042` | PM | regulator leaks; opp-suspend + ASV0 rails; PMU/s2mps15; pwr-ctrl; pm_wrsti |
| `0014,0035` | MFC | v9 clocks/NV12; CMA + frame error recovery |
| `0015,0017,0023,0033` | Wi-Fi | brcmfmac D0/D3 handling, suspend_late, wedged MB |
| `0021,0022,0026` | UFS/sensors/BT | HS-G2; ssp UAF + bcm4773 IRQ; BT sleep pinctrl |
| `0024,0030,0032` | DTS | ASV0 GPU/A53/A57 voltages; LDO8 SRAM |

Platform `patches/` (33 files; 33/33 pass `git apply --check` against EvoX cnb / AOSP 17.0.0_r1 / lineage-24.0 heads, 2026-12-09):
| ID | 1-Line_Purpose |
| :--- | :--- |
| `art 0001`, `bionic 0001,0002` | 64 KiB alignment; arc4random fork fallback; linker placement |
| `build/make 0001` | cache_size + releasetools. **EvoX port:** `non_ab_ota.py` hunk dropped (lines absent in EvoX) |
| `build/release 0001,0002`, `build/soong 0001,0002` | CP2A flags; fsgen lib path; A53 erratum 835769 |
| `external/minigbm 0001,0002`, `external/v4l2_codec2 0001` | gralloc/camera buffers; flush race |
| `frameworks/base 0001,0003,0004,0006` | fonts null-safe; HWUI stretch; Choreographer; status bar (optional) |
| `frameworks/base 0002` | wallpaper-picker guard. **EvoX port (rewritten; compiles, runtime untested)** |
| `frameworks/base 0005` | keep shade window (optional). **EvoX port:** import context + offsets only |
| `frameworks/native 0001..0005`, `frameworks/opt/telephony 0001` | SF/libgui fixes; ICCID fallback |
| `hardware/interfaces 0001`, `hardware/samsung 0001`, `hardware/samsung_slsi/nfc 0001`, `hardware/samsung_slsi-linaro/exynos 0001,0002` | composer binder; FP dir; NFC reset; build trims |
| `system/tools/mkbootimg 0001`, `packages/apps/Settings 0001`, `packages/apps/Launcher3 0001,0002` | `--dt`; volume slider; Launcher3 (optional) |
| `vendor/gms 0001` | pico slim. **EvoX port:** rebased on EvoX `gms_pico.mk`, `GooglePackageInstaller` kept |

EvoX changes made on branch `evox-17` (2026-12-09, ARCHITECT):
| ID | Repo / Scope | 1-Line_Purpose |
| :--- | :--- | :--- |
| `R4` | gms 0001 (+Velvet); cap 3124019200 -> 3879731200 in `BoardConfigCommon.mk`, `build_rom.sh` | rebuild 4 12-11 19:09 (her order 18:53), 0 failures; system.new.dat 3,380,785,152 B. Carries R2 + boot 0044. |

## 4. OPEN_ISSUES & OPEN_WORKAROUNDS
- `[P1 I10 USER-VERIFIED, LOG PROOF STILL OWED]` Fingerprint enrol fails after first deep sleep without 0044. 0044 on device (readback ef54549b 2026-12-13). After r4 flash: HAL alive, 1 print, 0 HAL deaths, SPI normal (palSpiProtocol.c:1107), suspend_stats 0/0 (no sleep yet). NOT proven: unlock after unplugged sleep on r4, dmesg regulator-on-at-resume [R10], [R27].
- `[P2]` Golden issues carried over: hot under TikTok (80-87 C); one intermittent `pl330_irq_handler` external abort when switching audio apps; not reproducible.
- `[P2 I11 FIXED ON DEVICE 2026-12-13]` r4 flashed: Velvet 17.32.82 in /system/product/priv-app (pm path = system, installer null), Pixel Launcher is HOME, 0 crash. Launcher settings screen NOT opened by adb (activity name unresolved from shell; she confirmed it opens with Google present on 12-11).
- `OPEN_WORKAROUND:` none.

## 5. RULED_OUT_INDEX (carried from golden; full list and proofs in CHECKPOINT_HISTORY.md section 6)
| Symptom | Disproven_Hypothesis | Proof / Evidence |
| :--- | :--- | :--- |
| Rear camera missing on cold boot | bug in camera app / lens-facing metadata | `s5c73c2 10-003d` I2C `-ENXIO`; fixed by kernel `0005` |
| BT dead after deep sleep | missing firmware / rfkill / HAL fault | `rmmod`+`modprobe hci_uart` revives; `gpf4-1` dropped in sleep; fixed by `0026` |
| FP enrol error 8/2 | missing `/data/biometrics/fp/User_0`; gatekeeper `/efs/TEE` avc | sensor answers after HAL restart with neither changed; dmesg `ocp off` at suspend, no `on` at resume |
| Deep-sleep `Undefined instruction` | stale I-cache only (`0017`) | vmlinux compare showed bit-flip = rail brownout; fixed by `0031` |

## 6. LAST_STABILITY_AUDIT (`romstab` + `[R27]` Deep-Sleep)
- **Suite & Verdict:** EvoX adb smoke only; no romstab. ISSUES_20261210.md
- **Deep-Sleep (`[R27]`):** EvoX not run. Golden 20/20, 0 PMIC reboot.
- **Counts & Metrics:** r4 first boot 2026-12-13 19:29-19:32: boot_completed, Enforcing, 0 FATAL, no new tombstone, Wi-Fi associated, BT ON, 2 cameras registered, FP HAL alive 1 print, /system 413,940 KiB free. NOT tested on r4: camera preview/photo (no camera activity resolved from shell), launcher settings screen, FP unlock after sleep, headset/BT audio/GNSS/SIM, romstab/R27.
- **2026-12-13 issues (record only, her order 19:28):** (1) Kernel panic reboot ~19:18 BEFORE the flash, bootreason `kernel_panic,synchroomus_external_abort` = known golden pl330 pattern; ramoops kept on device /sys/fs/pstore, copy to laptop FAILED. r4 does not fix it. (2) adb push to /sdcard in Android reported success but file absent (cause unknown); push from TWRP to /data/media/0 worked + hash OK. (3) No build server. Waiting her signal for any fix.

## 7. NEXT_STEP
Rebuild 4 FLASHED 2026-12-13 19:28, booted, 0 crash (see section 6). Zip is for HER unit only. Waiting her signal (tired 19:28, server ended): record issues only. When resumed: (1) FP unlock after unplugged sleep + dmesg proof of 0044 [R10]; (2) camera preview/photo + launcher settings by hand; (3) [R27] 10-15 cycles; (4) headset after sleep, BT audio, GNSS, SIM, romstab; (5) kernel panic/pl330 if she wants it chased (needs a build server).
