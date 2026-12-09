# CHECKPOINT — zeroflte / Galaxy S6 Flat SM-G920F/I (Evolution X 17 `cnb` / Android 17) [HOT_STATE]
```yaml
UPDATED: "2026-12-10 05:48 WIB"
PHASE: 5   # rebuild 2 on device (flashed 01:34). Kernel fix 0044 boot.img built 05:45, NOT flashed
ACTIVE_ROLE: "BUILDER"   # ARCHITECT wrote 0044; BUILDER built kernel + bootimage
CURRENT_GOLDEN_ANCHOR: "rising17-zeroflte-261206-1255 (RisingOS 9, v19-codec-sleep-fix-0043). EvoX rebuild 2 boots but is not golden (no romstab/R27)."
KERNEL: "Linux 6.6.144-4k, eiarf/SM_G92X lineage-22.2-android15-6.6 + patches/kernel 0001..0044 + SukiSU-Nova (device runs 0001..0043)"
SELINUX: "Enforcing (golden and EvoX rebuild 2 on device)"
BUILD_TYPE: "user (as golden; user not asked)"
SIGNING: "test-keys (as golden)"
PARTITION_LAYOUT: "A-only, Legacy Static (no super), AVB/vbmeta N/A, /data f2fs (ext4 fallback) with no fileencryption flag in fstab, /metadata on CACHE"
PARTITION_CAPS_BYTES: { system: 3124019200, boot: 29360128, vendor: 0, recovery: 35651584, cache: 209715200 }
LAST_ARTIFACTS:   # golden + first EvoX boot.img/dt.img (from `m bootimage`, 23:21 WIB)
  ota_zip: { file: "RisingOS-9-261206-1255-VANILLA-COMMUNITY-zeroflte-ota.zip", bytes: 1484695016, sha256: "c6e803453cec5a26feb507d37c5c5a104c5ad503b22e2abe31d87045b4576174" }
  boot_img: { file: "boot_261206-1255.img", bytes: 26269712, sha256: "72ebba3b894fbeb167e7bc8624c55cc49e960b19daf60e76150ba5d0e3d74224" }
  dt_img: { file: "dt_261206-1255.img", bytes: 88064, sha256: "edc23e8221cca822afd2227e83e3fcbd3edd2b102cda60a1fb4cc47be8267933" }
  evox_ota_zip: { file: "EvolutionX-17.0-20261209-zeroflte-12.5-Unofficial.zip", note: "rebuild 2 (build 1 27b9dbb0… superseded)", bytes: 1639614492, sha256: "63cd90ceae750d82c9b9189ff3c6d778247d18a81c74048a612228418baca2b2", url: "https://ferrari.serverhive.in/eiarf/evox17-zeroflte/" }
  evox_boot_img: { bytes: 26269712, sha256: "c2508193a5de58e9f75faa4376a99f34f471c531ba1e726bb9a546c17a24cb46" }
  evox_boot_kfix0044: { file: "boot_kfix0044_20261210.img", bytes: 26269712, sha256: "ef54549b75e528e1b39da29b1a8b5fce17e4db4741acf595bd70caff12d0b1f8", note: "UNTESTED, not flashed; laptop build fix + server web" }
  evox_dt_img: { bytes: 88064, note: "sha256 = golden dt_img (byte-identical)" }
CRITICAL_DO_NOT_DO:
  - "NEVER flash a build-generated recovery image (recovery_261206-0925.img stuck at Samsung logo). Keep TWRP_3.7.0-9-2-fakeman_zeroflte.img sha256=9e809b78c108d19fc5b3ea12768904c761af5af8166f8bdee2c8399dad652591"
  - "NEVER touch EFS, CPEFS, sboot/bootloader, param, persist [R21]. OTA must flash SYSTEM and BOOT only."
  - "NO repartition / PIT flash: user only asked about it (2026-12-09 21:41); not approved, no procedure audited."
  - "Flash: rebuild 2 order (01:02) is used up. Kernel fix 0044: user said 05:36 fix kernel but DO NOT flash yet. Flash BOOT only on her new order."
  - "Do not re-add ViPER or Dolby (user decision 2026-12-09)."
  - "No 20-min deep-sleep delay / wakelock workaround [R26]."
  - "Server: max 2 ROM sources, ask admin before risky changes; rental ends 2026-12-12 20:19 IST."
```
USER_ORDER (2026-12-09 22:12): run to a finished ROM zip without asking; fix build errors per guideline; every fix = patch in `patches/` wired in `apply_patches.sh` (or bundle edit) + a line in section 3, synced to all copies. Flash/repartition excluded.
USER_SCOPE (2026-12-09): EvoX 17 from `eiarf/zeroflte-android15-fixes` `rising-17`, same condition as golden, GApps, SukiSU-Nova kept, ViPER + Dolby removed, no camera/idle regressions.
BUNDLE: git branch `evox-17` (base commit 176f9e3). Copies: laptop `D:\evox17-zeroflte-manifest\`, Muse, server `~/zeroflte-evox17`. CHECKPOINT.md identical in all (sha256). Old: `CHECKPOINT_HISTORY.md` (grep only).

## 1. GOLDEN_ROLLBACK_ANCHORS
| Anchor_ID | Date | Git_Tag / Commit | Patches | Boot_SHA256 | OTA_SHA256 | Rollback_Cmd / Notes |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `v19-codec-sleep-fix-0043` | 2026-12-06 | `rising17-zeroflte-261206-1255` / `176f9e3` | `0001..0043` | `72ebba3b894f` | `c6e803453cec` | RisingOS 9 Vanilla, user, Enforcing. `git checkout rising17-zeroflte-261206-1255`; flash OTA in TWRP (SYSTEM+BOOT only) |

## 2. DO_NOT_BREAK_LIST (golden 261206-1255; NONE verified on EvoX yet)
| Subsystem | Status | Active_Patches / Config | Verified_Metric (golden 261206-1255) |
| :--- | :--- | :--- | :--- |
| Display & Touch | OK on golden | `s6_kms_hwcomposer` + minigbm (`external/minigbm 0001,0002`), composer 2.1 (`hardware/interfaces 0001`), kernel `0002,0016,0027`, blur off | 1440x2560 @ 60 Hz, panel S6E3HA2 |
| Audio & 3.5mm Jack | OK on golden | `zero-wm1840`, kernel `0004,0018,0041,0043`; Dolby effect (ID 11) REMOVED for EvoX | 48 kHz PCM16; 3/3 deep-sleep with headset, 0 madera IRQ storm, no `out_write` I/O error |
| Power / Thermal / Deep-Sleep | OK on golden | kernel `0006,0013,0020..0024,0030..0032,0034,0037..0040,0042`, clean `init.power.rc`, zram 2047 MiB lz4, ASV0 rails, `opp-suspend` | `[R27]` 20/20 deep-sleep, 0 PMIC WRSTBI reboot; 75 C idle/audio, 80-87 C TikTok |
| Camera & Video Codec | OK on golden | HW FIMC-IS ISP + SoftISP + ak7375 AF (`0005,0010,0029`), MFC v9 (`0014,0025,0035`), `v4l2_codec2 0001`, VP9 on SW decoder | 2 camera devices (rear s5c73c2/S5K2P2, front s5k4e6); HW AVC/HEVC/VP8 |
| Wi-Fi / BT / GNSS / RIL / FP | OK on golden | kernel `0015,0017,0023,0033,0026,0022,0011`, `hardware/samsung 0001`, `hardware/samsung_slsi/nfc 0001`, IR, bypass charging | BT crashed 0 times; 12 sensors; HAL deaths 0 |
| UX / SetupWizard / Fonts / Root | CHANGES on EvoX | SukiSU-Nova (kernel `0001`, `local_repos/sukisu_nova_kernel`, `SukiSU.apk`); EvoX GApps pico slim replaces Vanilla setup | golden: SukiSU v4.1.0, 204 fonts. EvoX: unknown |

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
| `frameworks/base 0002` | wallpaper-picker guard. **EvoX port (rewritten, NOT compiled yet)** |
| `frameworks/base 0005` | keep shade window (optional). **EvoX port:** import context + offsets only |
| `frameworks/native 0001..0005`, `frameworks/opt/telephony 0001` | SF/libgui fixes; ICCID fallback |
| `hardware/interfaces 0001`, `hardware/samsung 0001`, `hardware/samsung_slsi/nfc 0001`, `hardware/samsung_slsi-linaro/exynos 0001,0002` | composer binder; FP dir; NFC reset; build trims |
| `system/tools/mkbootimg 0001`, `packages/apps/Settings 0001`, `packages/apps/Launcher3 0001,0002` | `--dt`; volume slider; Launcher3 (optional) |
| `vendor/gms 0001` | pico slim. **EvoX port:** rebased on EvoX `gms_pico.mk`, `GooglePackageInstaller` kept |

EvoX changes made on branch `evox-17` (2026-12-09, ARCHITECT):
| ID | Repo / Scope | 1-Line_Purpose |
| :--- | :--- | :--- |
| `E01` | `manifests/zeroflte_evox17.xml` | renamed from `zeroflte_rising17.xml`; `packages/resources/apps` override removed (EvoX cnb tracks crDroid 16.0); 13 projects ls-remote OK |
| `E02` | `local_repos/vendor_lunaris_dolby` | Dolby repo deleted (user order); no other reference existed besides one comment |
| `E03` | `device_samsung_universal7420-common` | ViPER removed: apk, `libv4a_re_{32,64}.so`, 5 copy lines in `device-common.mk`, `v4a_re`/`v4a_standard_re` in `audio_effects.xml` |
| `E04` | `device_samsung_zeroflte/lineage_zeroflte.mk` | RisingOS flags replaced by `EVO_BUILD_TYPE := Unofficial`, `WITH_GMS ?= true`, `TARGET_USES_PICO_GAPPS ?= true`; `RISING_*` About-phone vars removed |
| `E05` | `scripts/` | 5 kept scripts switched to Evolution-X `cnb`, `lunch lineage_zeroflte-cp2a-<variant>`, `m evolution`, default ROM dir `$HOME/evox17`, GMS on by default |
| `E06` | `scripts/` | removed 9 RisingOS/old-server scripts with hard-coded paths or a password prompt |
| `E07` | `patches/vendor/rising`, `patches/vendor/addons` | deleted + unwired: those repos do not exist in EvoX |
| `E08` | `preflight_check.sh`, `BUILD_HANDOFF.md`, `CHECKPOINT.md` | new; old checkpoint moved to `CHECKPOINT_HISTORY.md` |

## 4. OPEN_ISSUES & OPEN_WORKAROUNDS
- `[P0 FIXED+VERIFIED 01:40]` Launcher3 crash loop (gms 0001 now keeps NexusLauncherRelease). After reflash: home = nexuslauncher, 0 FATAL, 0 tombstone. Rebuild 2 also: face unlock on; postboot te +3 allows (those 3 denials gone). Open: see ISSUES_20261210.md.
- `[P2]` `apply_patches.sh` uses plain `git apply` (idempotent), no `git commit` as [R04] words it.
- `[P1 I10 FIX UNVERIFIED]` Fingerprint enrol fails after first deep sleep: `vfsspi_pm_suspend` cuts LDO/OCP, resume never restores -> TA "FP Sensor is out of order", error 8/2. Proof: logs/evox_20261210_fp; HAL restart (reopen -> LDO on) revives sensor. Fix = kernel `0044`; needs BOOT flash + enrol + unlock after sleep + [R27]. Golden has same code (unverified there). Face unlock enrol OK (user 05:36).
- `[P2]` Golden issues carried over: hot under TikTok (80-87 C); one intermittent `pl330_irq_handler` external abort when switching audio apps; not reproducible.
- `[P3]` 3 overlay `config.xml` carry CRLF since golden; left as is.
- `[P3]` Shared build server is slow; lower `-j` on OOM [R18].
- `OPEN_WORKAROUND:` none.

## 5. RULED_OUT_INDEX (carried from golden; full list and proofs in CHECKPOINT_HISTORY.md section 6)
| Symptom | Disproven_Hypothesis | Proof / Evidence |
| :--- | :--- | :--- |
| Rear camera missing on cold boot | bug in camera app / lens-facing metadata | `s5c73c2 10-003d` I2C `-ENXIO`; fixed by kernel `0005` |
| BT dead after deep sleep | missing firmware / rfkill / HAL fault | `rmmod`+`modprobe hci_uart` revives; `gpf4-1` dropped in sleep; fixed by `0026` |
| FP enrol error 8/2 | missing `/data/biometrics/fp/User_0`; gatekeeper `/efs/TEE` avc | sensor answers after HAL restart with neither changed; dmesg `ocp off` at suspend, no `on` at resume |
| Deep-sleep `Undefined instruction` | stale I-cache only (`0017`) | vmlinux compare showed bit-flip = rail brownout; fixed by `0031` |

## 6. LAST_STABILITY_AUDIT (`romstab` + `[R27]` Deep-Sleep)
- **Suite & Verdict:** EvoX adb smoke 00:52 WIB: boots, Enforcing; state checks pass; rear+front camera OK (user). ISSUES_20261210.md
- **Deep-Sleep (`[R27]`):** EvoX: not run. Golden: 20/20, 0 PMIC reboot.
- **Counts & Metrics:** Rebuild 2 on device 01:40 (uptime 4 min): Enforcing, 0 FATAL, 0 tombstone, 0 panic, 2 cameras, /system 771M free on device (image: 74.1 MiB free vs 3124019200 cap), BOOT sha = c2508193…, RECOVERY still TWRP 9e809b78….

## 7. NEXT_STEP
Kernel 0044 built 05:45 (3:32, 0 errors): boot.img fits cap, dt.img = golden, Module.symvers unchanged so the 152 .ko on /system still match [R04]. WAIT for her flash order (BOOT only, TWRP kept). After flash: FP enrol, unlock after unplugged sleep, [R27] 10-15 cycles, then headset/BT/GNSS/SIM, romstab. Cleanup owed on S6: stop logcat recorder, rm /data/local/tmp/fp_live.txt* fp_all.txt fp.sh (phone was unplugged 05:46).
