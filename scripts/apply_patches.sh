#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUNDLE_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
ROM_DIR="${1:-${ROM_DIR:-$HOME/rising17}}"
PATCH_ROOT="$BUNDLE_DIR/patches"
SKIP_GMS="${SKIP_GMS:-1}"

if [[ ! -d "$ROM_DIR/.repo" && ! -d "$ROM_DIR/build/make" ]]; then
    echo "error: ROM_DIR ($ROM_DIR) does not look like an Android source tree" >&2
    exit 1
fi

apply_patch() {
    local target_rel="$1"
    local patch_file="$2"
    local repo_dir="$ROM_DIR/$target_rel"

    if [[ ! -d "$repo_dir" ]]; then
        echo "[WARN] Target directory missing, skipping: $target_rel ($patch_file)"
        return 0
    fi

    if git -C "$repo_dir" apply --reverse --check "$patch_file" >/dev/null 2>&1; then
        echo "[SKIP] Already applied: $target_rel/$(basename "$patch_file")"
        return 0
    fi

    if ! git -C "$repo_dir" apply --check "$patch_file"; then
        echo "[FAIL] Patch conflict in $target_rel: $patch_file" >&2
        exit 1
    fi

    git -C "$repo_dir" apply "$patch_file"
    echo "[OK]   Applied: $target_rel/$(basename "$patch_file")"
}

# For UI patches on heavily RisingOS-customized repos (SystemUI / Launcher3),
# apply cleanly when context matches and warn instead of aborting if RisingOS diverged.
apply_optional_patch() {
    local target_rel="$1"
    local patch_file="$2"
    local repo_dir="$ROM_DIR/$target_rel"

    if [[ ! -d "$repo_dir" ]]; then
        echo "[WARN] Optional target missing, skipping: $target_rel ($(basename "$patch_file"))"
        return 0
    fi

    if git -C "$repo_dir" apply --reverse --check "$patch_file" >/dev/null 2>&1; then
        echo "[SKIP] Already applied (optional): $target_rel/$(basename "$patch_file")"
        return 0
    fi

    if git -C "$repo_dir" apply --check "$patch_file" >/dev/null 2>&1; then
        git -C "$repo_dir" apply "$patch_file"
        echo "[OK]   Applied (optional): $target_rel/$(basename "$patch_file")"
        return 0
    fi

    echo "[WARN] Optional patch skipped (RisingOS tree diverged): $target_rel/$(basename "$patch_file")"
    return 0
}

echo "=== Applying platform + Linux 6.18 CP2A patches into $ROM_DIR ==="

# 64 KiB contiguous TLB alignment (pairs with 6.18 exec_folio_order)
apply_patch "art"                                     "$PATCH_ROOT/art/0001-Align-boot-image-and-oat-files-to-64KiB-for-contiguo.patch"
apply_patch "bionic"                                  "$PATCH_ROOT/bionic/0001-arc4random-fall-back-to-fork-detection-without-MADV_WIPEONFORK.patch"
apply_patch "bionic"                                  "$PATCH_ROOT/bionic/0002-linker-place-library-code-where-arm64-can-map-it-wit.patch"

# Build / release / Soong (cache_size, CP2A aconfig flags, A53 erratum 835769)
apply_patch "build/make"                              "$PATCH_ROOT/build/make/0001-build-make-zeroflte-cache-size-and-releasetools.patch"
apply_patch "build/release"                           "$PATCH_ROOT/build/release/0001-cp2a-enable-buffer-stuffing-multi-recovery-and-its-delay-bound.patch"
apply_patch "build/release"                           "$PATCH_ROOT/build/release/0002-cp2a-turn-off-the-blur-era-SystemUI-shade-flags.patch"
apply_patch "build/soong"                             "$PATCH_ROOT/build/soong/0001-fsgen-install-lib-and-lib64-copies-at-their-literal-path.patch"
apply_patch "build/soong"                             "$PATCH_ROOT/build/soong/0002-rust-work-around-Cortex-A53-erratum-835769-on-arm64.patch"

# Graphics / Media HALs
apply_patch "external/minigbm"                        "$PATCH_ROOT/external/minigbm/0001-cros-gralloc-panfrost-simpledrm-card-nodes-aidl.patch"
apply_patch "external/minigbm"                        "$PATCH_ROOT/external/minigbm/0002-Keep-Exynos-camera-buffers-off-the-display-planes.patch"
apply_patch "external/v4l2_codec2"                    "$PATCH_ROOT/external/v4l2_codec2/0001-drop-abandoned-work-on-flush-race.patch"

# Frameworks (core fixes + HWUI stretch shader + Choreographer/SurfaceFlinger/libgui stuffing recovery)
apply_patch "frameworks/base"                         "$PATCH_ROOT/frameworks/base/0001-fontmanager-systemfonts-null-safe-and-watchdog-timeout.patch"
apply_patch "frameworks/base"                         "$PATCH_ROOT/frameworks/base/0002-systemui-guard-missing-wallpaper-picker-intent.patch"
apply_patch "frameworks/base"                         "$PATCH_ROOT/frameworks/base/0003-hwui-compute-the-stretch-terms-once-per-axis.patch"
apply_patch "frameworks/base"                         "$PATCH_ROOT/frameworks/base/0004-Choreographer-start-stuffing-recovery-from-SurfaceFlinger-s-report.patch"
apply_optional_patch "frameworks/base"                "$PATCH_ROOT/frameworks/base/0005-SystemUI-keep-the-notification-shade-window-shown-wh.patch"
apply_optional_patch "frameworks/base"                "$PATCH_ROOT/frameworks/base/0006-SystemUI-keep-the-home-status-bar-shown-under-the-expanded-shade.patch"

apply_patch "frameworks/native"                       "$PATCH_ROOT/frameworks/native/0001-gralloc2-gralloc5-renderengine-egl-loader.patch"
apply_patch "frameworks/native"                       "$PATCH_ROOT/frameworks/native/0002-timestats-silence-renderengine-max-size-logspam.patch"
apply_patch "frameworks/native"                       "$PATCH_ROOT/frameworks/native/0003-surfaceflinger-clear-the-power-mode-jank-flag-on-a-composited-frame.patch"
apply_patch "frameworks/native"                       "$PATCH_ROOT/frameworks/native/0004-surfaceflinger-report-a-stuffed-queue-to-the-app-s-vsync.patch"
apply_patch "frameworks/native"                       "$PATCH_ROOT/frameworks/native/0005-libgui-drain-a-standing-buffer-after-a-run-of-blocked-release-waits.patch"

apply_patch "frameworks/opt/telephony"                "$PATCH_ROOT/frameworks/opt/telephony/0001-uicc-fall-back-to-the-SIM-records-ICCID.patch"

# Hardware HALs (composer binder, stock G920F fingerprint template dir, S.LSI pre-N7 NFC CORE_RESET, Exynos)
apply_patch "hardware/interfaces"                     "$PATCH_ROOT/hardware/interfaces/0001-graphics-composer-2.1-service-stays-on-dev-binder.patch"
apply_patch "hardware/samsung"                        "$PATCH_ROOT/hardware/samsung/0001-aidl-fingerprint-look-for-templates-in-the-stock-library-s-directory.patch"
apply_patch "hardware/samsung_slsi/nfc"               "$PATCH_ROOT/hardware/samsung_slsi/nfc/0001-nfc-complete-open-on-CORE_RESET-for-pre-N7-chips.patch"
apply_patch "hardware/samsung_slsi-linaro/exynos"     "$PATCH_ROOT/hardware/samsung_slsi-linaro/exynos/0001-ssp-keep-the-unused-StrongBox-code-out-of-the-build.patch"
apply_patch "hardware/samsung_slsi-linaro/exynos"     "$PATCH_ROOT/hardware/samsung_slsi-linaro/exynos/0002-exynos-keep-the-HIDL-dumpstate-and-unit-tests-out-of-the-build.patch"

# Bootimg & Apps
apply_patch "system/tools/mkbootimg"                  "$PATCH_ROOT/system/tools/mkbootimg/0001-mkbootimg-add-support-for-dt.patch"
apply_patch "packages/apps/Settings"                  "$PATCH_ROOT/packages/apps/Settings/0001-settings-volume-slider-skip-missing-action-max-changed.patch"
apply_optional_patch "packages/apps/Launcher3"        "$PATCH_ROOT/packages/apps/Launcher3/0001-Launcher3-keep-task-windows-square-when-windows-have.patch"
apply_optional_patch "packages/apps/Launcher3"        "$PATCH_ROOT/packages/apps/Launcher3/0002-Launcher3-open-apps-in-250-ms-instead-of-500.patch"

if [[ "$SKIP_GMS" != "1" && -d "$ROM_DIR/vendor/gms" ]]; then
    apply_patch "vendor/gms"                          "$PATCH_ROOT/vendor/gms/0001-gms-pico-slim-for-3gb-ram-and-small-system.patch"
else
    echo "[SKIP] vendor/gms patch skipped (SKIP_GMS=$SKIP_GMS)"
fi

if [[ -d "$ROM_DIR/vendor/addons" ]]; then
    apply_patch "vendor/addons"                       "$PATCH_ROOT/vendor/addons/0001-addons-drop-optional-heavy-emoji-fonts-for-small-system.patch"
fi

if [[ -d "$ROM_DIR/vendor/rising" ]]; then
    apply_patch "vendor/rising"                       "$PATCH_ROOT/vendor/rising/0001-rising-slim-optional-prebuilts-for-small-system.patch"
fi

echo "=== All platform patches verified and applied ==="
