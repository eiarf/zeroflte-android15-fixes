#!/usr/bin/env bash
# preflight_check.sh - static QA gate [R15] for zeroflte Evolution X 17 (cnb).
# Usage:
#   bash preflight_check.sh              # bundle-only static checks (Phase 0, any host)
#   bash preflight_check.sh <ROM_DIR>    # + tree checks after sync / local repos / apply_patches.sh
# Env: OFFLINE=1 skips the git ls-remote manifest check.
# Read-only: never syncs, builds, applies or flashes anything. Exit 0 = pass.
set -uo pipefail

BUNDLE_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROM_DIR="${1:-}"
OFFLINE="${OFFLINE:-0}"
MANIFEST="$BUNDLE_DIR/manifests/zeroflte_evox17.xml"
FAILS=0
pass() { echo "[PASS] $*"; }
fail() { echo "[FAIL] $*"; FAILS=$((FAILS + 1)); }

echo "=== preflight_check.sh (bundle: $BUNDLE_DIR, rom: ${ROM_DIR:-<none, static only>}) ==="

# 1. XML/JSON syntax, powerhint Actions<->Nodes, kernel/dt tools, device-tree invariants
if python3 "$BUNDLE_DIR/scripts/verify_setup.py" >/tmp/preflight_verify_setup.log 2>&1; then
    pass "scripts/verify_setup.py: $(grep -c '^\[PASS\]' /tmp/preflight_verify_setup.log) checks, 0 failures"
else
    fail "scripts/verify_setup.py failed (see /tmp/preflight_verify_setup.log)"
    grep '^\[FAIL\]' /tmp/preflight_verify_setup.log | head -20
fi

# 2. bash -n on every shell script; zero CRLF in .sh .rc .mk .bp .patch
SH_BAD=0
while IFS= read -r f; do
    bash -n "$f" 2>/dev/null || { fail "bash -n: $f"; SH_BAD=1; }
done < <(find "$BUNDLE_DIR" -path "$BUNDLE_DIR/.git" -prune -o -type f -name '*.sh' -print)
[[ $SH_BAD == 0 ]] && pass "bash -n OK on all .sh files"
crlf_scan() { find "$BUNDLE_DIR" -path "$BUNDLE_DIR/.git" -prune -o -type f \( "$@" \) -print0 | xargs -0 grep -lI $'\r' 2>/dev/null || true; }
CRLF_LIST="$(crlf_scan -name '*.sh' -o -name '*.rc' -o -name '*.mk' -o -name '*.bp' -o -name '*.patch')"
if [[ -z "$CRLF_LIST" ]]; then pass "zero CRLF in .sh/.rc/.mk/.bp/.patch"; else fail "CRLF found in: $CRLF_LIST"; fi
# .xml/.py are outside the [R15] list: report only (3 overlay config.xml carry CRLF since the RisingOS golden baseline)
CRLF_WARN="$(crlf_scan -name '*.xml' -o -name '*.py')"
[[ -n "$CRLF_WARN" ]] && echo "[WARN] CRLF in non-gated files (unchanged from golden baseline): $(echo "$CRLF_WARN" | wc -l) file(s)"

# 3. Patch inventory: kernel 0001..0043 present, every platform patch wired in apply_patches.sh and vice versa
KCOUNT="$(find "$BUNDLE_DIR/patches/kernel" -maxdepth 1 -name '00*.patch' | wc -l)"
if [[ "$KCOUNT" == 43 ]]; then pass "kernel patches: 43 files (0001..0043)"; else fail "kernel patches: expected 43, found $KCOUNT"; fi
for n in $(seq -w 1 43); do
    ls "$BUNDLE_DIR/patches/kernel/00${n}-"*.patch >/dev/null 2>&1 || fail "kernel patch 00${n} missing"
done
WIRE_BAD=0
while IFS= read -r p; do
    rel="${p#"$BUNDLE_DIR/patches/"}"
    grep -qF "$rel" "$BUNDLE_DIR/scripts/apply_patches.sh" || { fail "platform patch not wired in apply_patches.sh: $rel"; WIRE_BAD=1; }
done < <(find "$BUNDLE_DIR/patches" -path "$BUNDLE_DIR/patches/kernel" -prune -o -type f -name '*.patch' -print)
while IFS= read -r rel; do
    [[ -f "$BUNDLE_DIR/patches/$rel" ]] || { fail "apply_patches.sh references missing patch: $rel"; WIRE_BAD=1; }
done < <(grep -oE '\$PATCH_ROOT/[^"]+\.patch' "$BUNDLE_DIR/scripts/apply_patches.sh" | sed 's|\$PATCH_ROOT/||')
[[ $WIRE_BAD == 0 ]] && pass "all platform patches wired in apply_patches.sh, all referenced patches exist"

# 4. EvoX scope: no ViPER / Dolby / RisingOS-only leftovers, no foreign lunch targets
LEFT="$(grep -rIlE -i 'viper4|libv4a|v4a_re|lunaris|dolby' "$BUNDLE_DIR/local_repos" "$BUNDLE_DIR/scripts" "$BUNDLE_DIR/manifests" 2>/dev/null || true)"
if [[ -z "$LEFT" ]]; then pass "no ViPER/Dolby references in local_repos, scripts, manifests"; else fail "ViPER/Dolby leftovers: $LEFT"; fi
[[ -e "$BUNDLE_DIR/local_repos/vendor_lunaris_dolby" ]] && fail "local_repos/vendor_lunaris_dolby still present"
LEFT="$(grep -rnE 'riseup|RisingOS-Revived/android|vendor/rising|vendor/addons|RISING_' "$BUNDLE_DIR/scripts" "$BUNDLE_DIR/manifests" "$BUNDLE_DIR/local_repos"/device_samsung_*/*.mk 2>/dev/null || true)"
if [[ -z "$LEFT" ]]; then pass "no RisingOS-only build hooks in scripts/manifest/product makefiles"; else fail "RisingOS leftovers: $LEFT"; fi
if grep -q 'lineage_zeroflte.mk' "$BUNDLE_DIR/local_repos/device_samsung_zeroflte/AndroidProducts.mk" \
   && ! grep -E 'lineage_[a-z0-9]+' -o "$BUNDLE_DIR/local_repos/device_samsung_zeroflte/AndroidProducts.mk" | grep -qv 'lineage_zeroflte'; then
    pass "AndroidProducts.mk exposes only lineage_zeroflte"
else
    fail "AndroidProducts.mk contains a foreign product"
fi
for f in device_samsung_universal7420-common/prebuilt/apps/SukiSU.apk sukisu_nova_kernel; do
    [[ -e "$BUNDLE_DIR/local_repos/$f" ]] || fail "SukiSU-Nova component missing: local_repos/$f"
done
pass "SukiSU-Nova components present (manager apk + kernel source)"

# 5. Manifest: well-formed, no ROM core path replaced [R12], every remote+revision exists
python3 - "$MANIFEST" <<'PYEOF' || FAILS=$((FAILS + 1))
import sys, xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
bad = [e.get("path") for e in root.iter("project")
       if not e.get("path", "").startswith(("device/", "kernel/", "kernel_src/", "vendor/", "hardware/"))]
bad += ["remove-project:" + (e.get("name") or e.get("path")) for e in root.iter("remove-project")]
if bad:
    print("[FAIL] manifest touches non device/kernel/vendor/hardware paths:", bad); sys.exit(1)
print("[PASS] manifest isolation OK (%d projects, device/kernel/vendor/hardware only)" % len(list(root.iter("project"))))
PYEOF
if [[ "$OFFLINE" == 1 ]]; then
    echo "[SKIP] git ls-remote manifest check (OFFLINE=1)"
else
    LS_BAD=0
    while IFS='|' read -r name rev; do
        if git ls-remote --exit-code --heads "https://github.com/$name" "$rev" >/dev/null 2>&1; then
            echo "       ls-remote ok: $name @ $rev"
        else
            fail "ls-remote: branch '$rev' not found in https://github.com/$name"; LS_BAD=1
        fi
    done < <(python3 -c "import sys,xml.etree.ElementTree as E
for e in E.parse(sys.argv[1]).getroot().iter('project'): print(e.get('name')+'|'+e.get('revision'))" "$MANIFEST")
    for pair in "Evolution-X/manifest|cnb" "Evolution-X/vendor_evolution|cnb" "Evolution-X/vendor_gms|cnb"; do
        git ls-remote --exit-code --heads "https://github.com/${pair%|*}" "${pair#*|}" >/dev/null 2>&1 \
            || { fail "ls-remote: ${pair#*|} not found in ${pair%|*}"; LS_BAD=1; }
    done
    [[ $LS_BAD == 0 ]] && pass "every manifest remote + revision exists (git ls-remote), Evolution-X cnb reachable"
fi

# 6. Tree checks (only with ROM_DIR, after sync + server_sync_and_setup.sh)
if [[ -n "$ROM_DIR" ]]; then
    if [[ ! -f "$ROM_DIR/build/envsetup.sh" ]]; then
        fail "ROM_DIR=$ROM_DIR has no build/envsetup.sh (not synced?)"
    else
        while IFS= read -r p; do
            rel="${p#"$BUNDLE_DIR/patches/"}"; repo="$ROM_DIR/$(dirname "$rel")"
            if [[ ! -d "$repo" ]]; then fail "patch target repo missing in tree: $(dirname "$rel")"; continue; fi
            if git -C "$repo" apply --reverse --check "$p" >/dev/null 2>&1; then :
            elif grep -qF "apply_optional_patch" <(grep -F "$rel" "$BUNDLE_DIR/scripts/apply_patches.sh"); then
                echo "[WARN] optional patch not applied: $rel"
            else fail "patch not applied in tree: $rel"; fi
        done < <(find "$BUNDLE_DIR/patches" -path "$BUNDLE_DIR/patches/kernel" -prune -o -type f -name '*.patch' -print)
        pass "applied-state check done for platform patches"
        for f in device/samsung/zeroflte/lineage_zeroflte.mk device/samsung/universal7420-common/BoardConfigCommon.mk \
                 vendor/nk vendor/samsung/zeroflte/zeroflte-vendor.mk vendor/samsung/universal7420-common/universal7420-common-vendor.mk \
                 vendor/lineage/config/common_full_phone.mk vendor/gms/gms_pico.mk device/lineage/sepolicy/exynos/sepolicy.mk \
                 hardware/samsung_slsi-linaro/config/BoardConfig7420.mk device/samsung_slsi/sepolicy/sepolicy.mk kernel_src/SM_G92X; do
            [[ -e "$ROM_DIR/$f" ]] || fail "missing in tree: $f"
        done
        for d in device/samsung/universal7420-common/prebuilt/soundfx vendor/lunaris packages/apps/ViPER4AndroidFX; do
            [[ -e "$ROM_DIR/$d" ]] && fail "must not exist in tree: $d"
        done
        LFS="$(grep -rIl --include='*.apk' --include='*.so' --include='*.apex' --include='*.capex' --include='*.bin' \
              'version https://git-lfs.github.com/spec/v1' "$ROM_DIR/vendor/gms" "$ROM_DIR/vendor/samsung" 2>/dev/null | head -5 || true)"
        if [[ -z "$LFS" ]]; then pass "zero Git LFS pointer files in vendor/gms and vendor/samsung"; else fail "unpulled Git LFS pointers: $LFS"; fi
    fi
fi

echo "==================================================="
if (( FAILS > 0 )); then echo "PREFLIGHT FAILED ($FAILS issue(s))"; exit 1; fi
echo "PREFLIGHT PASSED (0 failures)"
exit 0
