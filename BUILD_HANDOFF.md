# BUILD_HANDOFF — zeroflte Evolution X 17 (cnb) [frozen by ARCHITECT 2026-12-09 22:10 WIB]
```yaml
HANDOFF_STATUS: READY          # scope: Phase 1 (sync -> smoke ladder up to `m bootimage`). See READY_BASIS and NOT_PROVEN below.
DEVICE: "zeroflte"             # Samsung Galaxy S6 Flat SM-G920F/I, Exynos 7420
ROM_TARGET: "Evolution X 17.0 (v12.5), Android 17, manifest branch cnb, Unofficial, GApps (pico, slim)"
LUNCH_TARGET: "lineage_zeroflte-cp2a-user"
BUILD_VARIANT: "user"          # same as golden 261206-1255; user has not separately confirmed user vs userdebug for the first EvoX boot
SIGNING_MODE: "test-keys"      # same as golden; no release keys exist in the bundle
TOOLCHAIN: "Kernel: clang auto-detected from <ROM_DIR>/prebuilts/clang/host/linux-x86/clang-r*/bin (golden Image was built with Android clang 20.0.0 r547379, LLD 20); fallback on server: Ubuntu clang 18.1.3 + LLD 18.1.3. ROM: the tree's own prebuilts."
PARTITION_LAYOUT:
  slot_type: "A-only"
  partition_type: "Legacy_Static"
  avb_vbmeta: "N/A (no AVB; AB_OTA_UPDATER := false)"
  fbe_fstab_mode: "no fileencryption flag in fstab.samsungexynos7420.zero; /data f2fs (ext4 fallback), /metadata on CACHE; DO NOT change"
  caps_bytes: { system: 3124019200, boot: 29360128, vendor: 0, super: 0, recovery: 35651584, cache: 209715200 }
STOCK_FIRMWARE_BASE: "UNKNOWN - not recorded in the source checkpoint. Blobs = eiarf/proprietary_vendor_samsung lineage-24.0-KRNL6.18 @373604d, unchanged from golden 261206-1255."

SERVER:   # read over SSH 2026-12-09 21:55-22:05 WIB
  host_alias: "buildsrv (waffle.serverhive.in, user eiarf)"
  os: "Ubuntu 24.04.5 x86_64"
  nproc: 4
  ram: "755 GB shared, about 394 GB available, no swap"
  load: "load average 240-420 with ~75 users (heavily shared; builds will be slow)"
  disk: "/serverhive3 5.2T free"
  tools_present: "git 2.43.0, git-lfs 3.4.1, repo launcher 2.36, python 3.12.3, tmux, ccache 4.9.1, openjdk 21, clang/lld 18.1.3, bc bison flex make gcc aarch64-linux-gnu-gcc zip unzip rsync curl simg2img lz4 xxd cpio openssl"
  ulimit_n: "soft 1024, hard 1048576 (raise soft limit in the build shell)"
  ROM_DIR: "/serverhive3/eiarf/evox17"                # does not exist yet
  BUNDLE_DIR: "/serverhive3/eiarf/zeroflte-evox17"
  download_dir: "/var/www/html/eiarf -> https://ferrari.serverhive.in/eiarf/"
  rules: "max 2 ROM sources at a time (this is 1); ask an admin before risky changes; rental ends 2026-12-12 20:19 IST"

MANIFEST_REPOS_VERIFIED:   # git ls-remote 2026-12-09 (re-checked by preflight_check.sh 22:00 WIB)
  - { path: ".repo/manifests", url: "https://github.com/Evolution-X/manifest", branch: "cnb", lfs: false, ls_remote_ok: true }
  - { path: "vendor/lineage", url: "https://github.com/Evolution-X/vendor_evolution", branch: "cnb", lfs: false, ls_remote_ok: true }
  - { path: "vendor/gms", url: "https://github.com/Evolution-X/vendor_gms", branch: "cnb", lfs: true, ls_remote_ok: true }
  - { path: "kernel_src/SM_G92X", url: "https://github.com/eiarf/SM_G92X", branch: "lineage-22.2-android15-6.6", lfs: false, ls_remote_ok: true }
  - { path: "kernel/samsung/universal7420", url: "https://github.com/project289/android_kernel_samsung_universal7420", branch: "lineage-22.1", lfs: false, ls_remote_ok: true }
  - { path: "vendor/samsung", url: "https://github.com/eiarf/proprietary_vendor_samsung", branch: "lineage-24.0-KRNL6.18", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi-linaro/exynos", url: "https://github.com/samsungexynos7420/android_hardware_samsung_slsi-linaro_exynos", branch: "lineage-21.0", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi-linaro/exynos5", url: "https://github.com/samsungexynos7420/android_hardware_samsung_slsi-linaro_exynos5", branch: "lineage-21.0", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi-linaro/openmax", url: "https://github.com/samsungexynos7420/android_hardware_samsung_slsi-linaro_openmax", branch: "lineage-21.0", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi-linaro/graphics", url: "https://github.com/samsungexynos7420/android_hardware_samsung_slsi-linaro_graphics", branch: "lineage-21.0", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi-linaro/config", url: "https://github.com/samsungexynos7420/android_hardware_samsung_slsi-linaro_config", branch: "lineage-21.0", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi-linaro/codec2", url: "https://github.com/samsungexynos7420/android_hardware_samsung_slsi-linaro_codec2", branch: "lineage-21", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi-linaro/interfaces", url: "https://github.com/LineageOS/android_hardware_samsung_slsi-linaro_interfaces", branch: "lineage-24.0", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung_slsi/nfc", url: "https://github.com/LineageOS/android_hardware_samsung_slsi_nfc", branch: "lineage-24.0", lfs: false, ls_remote_ok: true }
  - { path: "hardware/samsung", url: "https://github.com/LineageOS/android_hardware_samsung", branch: "lineage-24.0", lfs: false, ls_remote_ok: true }
  - { path: "device/samsung_slsi/sepolicy", url: "https://github.com/LineageOS/android_device_samsung_slsi_sepolicy", branch: "lineage-24.0", lfs: false, ls_remote_ok: true }
LOCAL_REPOS_FROM_BUNDLE:   # copied into the tree by scripts/server_sync_and_setup.sh, not manifest projects
  - "local_repos/device_samsung_universal7420-common -> device/samsung/universal7420-common"
  - "local_repos/device_samsung_zeroflte -> device/samsung/zeroflte"
  - "local_repos/vendor_nk -> vendor/nk"
  - "local_repos/sukisu_nova_kernel -> kernel_src/SM_G92X/drivers/kernelsu (by scripts/build_kernel_linux.sh)"

REQUIRED_COMMANDS_IN_ORDER:   # run inside tmux on buildsrv, tee build.log, 15-min watchdog [R18][R25]
  - "export B=/serverhive3/eiarf/zeroflte-evox17 R=/serverhive3/eiarf/evox17; ulimit -n 65536; mkdir -p $R && cd $R"
  - "repo init -u https://github.com/Evolution-X/manifest -b cnb --git-lfs"
  - "mkdir -p .repo/local_manifests && cp -f $B/manifests/zeroflte_evox17.xml .repo/local_manifests/zeroflte.xml"
  - "repo sync -c -j4 --force-sync --no-clone-bundle --no-tags --retry-fetches=5"
  - "git -C vendor/gms lfs pull"
  - "INIT_ONLY=1 SKIP_GMS=0 bash $B/scripts/server_sync_and_setup.sh $R   # installs the 3 local repos, then runs apply_patches.sh (33 patches)"
  - "# extract_blobs.sh: N/A - blobs come from the vendor/samsung manifest project"
  - "bash $B/preflight_check.sh $R"
  - "JOBS=4 bash $B/scripts/build_kernel_linux.sh $R   # Linux 6.6.144 + 0001..0043 + SukiSU-Nova -> device/samsung/universal7420-common/prebuilt"
  - "source build/envsetup.sh && lunch lineage_zeroflte-cp2a-user"
  - "m nothing"
  - "m selinux_policy"
  - "m check-vintf-all"
  - "m bootimage"
  - "# STOP. Full build (`WITH_GMS=true BUILD_TYPE=user JOBS=4 bash $B/scripts/build_rom.sh $R` = m evolution) is a separate step [R03][R09]."

BUILDER_LOCKED_FILES:   # NEVER edit without ARCHITECT escalation
  - ".repo/local_manifests/*.xml"
  - "kernel/**/dts/**"
  - "kernel_src/SM_G92X/arch/arm64/boot/dts/**"
  - "patches/kernel/**"
  - "device/**/fstab*"
  - "device/**/powerhint.json"
  - "device/**/sepolicy/**"
  - "device/**/init.power.rc"

KNOWN_RISKS_AND_PREAPPROVED_FIXES:
  - { symptom: "repo sync HTTP 429 / fetch errors", approved_fix: "retry with -j2..-j4 and --retry-fetches; no --force-remove-dirty" }
  - { symptom: "Phonesky.apk or other vendor/gms file is a ~130-byte LFS pointer", approved_fix: "git -C vendor/gms lfs pull, then rerun preflight" }
  - { symptom: "Killed / exit 137 / OutOfMemoryError (no swap, shared host)", approved_fix: "lower -j (4 -> 2); never patch source for it" }
  - { symptom: "optional patch reported as skipped (frameworks/base 0005/0006, Launcher3 0001/0002)", approved_fix: "none needed; record it in CHECKPOINT.md" }
  - { symptom: "frameworks/base 0002 fails to compile (ported by hand, never compiled)", approved_fix: "ESCALATE; do not drop the patch silently" }
  - { symptom: "m nothing: missing module / duplicate module / unknown PRODUCT_PACKAGES name from the EvoX tree", approved_fix: "ESCALATE (no BUILD_BROKEN_*, no silent package drops [R17])" }
  - { symptom: "kernel build picks system clang 18 instead of the tree's clang-r*", approved_fix: "set LLVM_BIN to the newest <ROM_DIR>/prebuilts/clang/host/linux-x86/clang-r*/bin and rerun" }
  - { symptom: "rebuilt dt.img differs from golden dt_261206-1255.img (88064 B, sha256 edc23e82...)", approved_fix: "record both hashes in CHECKPOINT.md and ESCALATE before any flash" }
  - { symptom: "system.img over 3124019200 bytes in the later full build", approved_fix: "ESCALATE with du/ls -lhS of system, product, system_ext; no user-facing removals without the user's OK [R06]" }
```

## READY_BASIS (checked 2026-12-09, ARCHITECT)
- `preflight_check.sh` (static mode) exits 0: `verify_setup.py` 42 checks / 0 failures, `bash -n` on all scripts, zero CRLF in .sh/.rc/.mk/.bp/.patch, kernel patches 0001..0043 present, 33 platform patches wired, no ViPER/Dolby/RisingOS hooks left, manifest isolation, ls-remote of all 13 manifest projects + Evolution-X cnb.
- 33/33 platform patches pass `git apply --check` against the current heads of the exact EvoX / AOSP / LineageOS repos they target (index-only check on blobless fetches).
- Every `inherit-product` / `include` target used by the device trees exists: checked in `Evolution-X/device_evolution_sepolicy` cnb (`exynos/sepolicy.mk`), `eiarf/proprietary_vendor_samsung` (4 vendor makefiles), `android_hardware_samsung_slsi-linaro_config` (`BoardConfig7420.mk`, `config.mk`), `android_device_samsung_slsi_sepolicy` (`sepolicy.mk`), `vendor_evolution` (`config/common_full_phone.mk`), plus bundle paths.
- Debug eyes: `CONFIG_PSTORE_RAM=y` in `arch/arm64/configs/zeroflte_gki.fragment` (eiarf/SM_G92X head), `slub_debug=FZP,kmalloc-16` via kernel 0012, USB configfs rc present.
- Kernel, DTS, power, thermal, fstab, sepolicy, powerhint: byte-identical to golden 261206-1255; the only device-tree edits are the ViPER removal and the EvoX product flags (CHECKPOINT.md E03, E04).

## NOT_PROVEN (cannot be known before sync/build; do not treat as done)
1. That every `PRODUCT_PACKAGES` name resolves in the EvoX tree [R12.4] -> `m nothing`.
2. That `frameworks/base 0002` (hand-ported) compiles.
3. That EvoX + slim pico GApps fits 3124019200 bytes, and that it boots to a launcher and setup flow without NexusLauncherRelease / SetupWizard prebuilts.
4. That the EvoX SELinux policy accepts the device sepolicy unchanged -> `m selinux_policy`.
5. Why the bundled prebuilt `dt.img` (86016 B) differs from the golden one (88064 B); the kernel is rebuilt from source instead.
6. Stock firmware base, and the user's choice of `user` vs `userdebug` and signing for the first EvoX build.
7. Nothing has been verified on a device. No flashing, no repartition is authorised by this handoff.
