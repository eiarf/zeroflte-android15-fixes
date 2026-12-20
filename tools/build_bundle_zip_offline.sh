#!/bin/sh
# Build bundle zip clean-install MagicOS8 zeroflte — OFFLINE ONLY.
# Tidak menyentuh HP/adb/laptop. Fail-closed: input wajib lengkap+berhash.
#
# Wajib (env):
#   SYSTEM_IMG        system.img ext4 final (vendor-in-system, ukuran = partisi SYSTEM)
#   BOOT_IMG          boot BakaSU 5a936eaa... (atau EXPECT_BOOT_SHA256 override tertulis)
#   UPDATE_BINARY     update-binary dari TWRP yang terbukti di device ini
#   MANIFEST_TSV      manifest freeze: path<TAB>size<TAB>sha256<TAB>label<TAB>asal
#   BY_NAME_SYSTEM    path by-name SYSTEM dari device (BELUM TERVERIFIKASI di dokumen)
#   BY_NAME_BOOT      path by-name BOOT dari device (BELUM TERVERIFIKASI di dokumen)
#   SYSTEM_SIZE_BYTES ukuran exact partisi SYSTEM byte (BELUM TERVERIFIKASI: hanya 9,42GB)
# Opsional: OUT_ZIP, EXPECT_BOOT_SHA256, ALLOW_NONFINAL=1 (sim saja, zip ditandai SIM)
set -eu
die(){ echo "ABORT: $*" >&2; exit 1; }
for v in SYSTEM_IMG BOOT_IMG UPDATE_BINARY MANIFEST_TSV BY_NAME_SYSTEM BY_NAME_BOOT SYSTEM_SIZE_BYTES; do
  eval "val=\${$v:-}"; [ -n "$val" ] || die "$v kosong (wajib inventaris freeze, jangan tebak)"
done
for f in "$SYSTEM_IMG" "$BOOT_IMG" "$UPDATE_BINARY" "$MANIFEST_TSV"; do
  [ -f "$f" ] || die "file tidak ada: $f"
done
case "$BY_NAME_SYSTEM$BY_NAME_BOOT" in *efs*|*EFS*|*modem*|*PARAM*|*recovery*) die "by-name terlarang";; esac
[ "$BY_NAME_SYSTEM" != "$BY_NAME_BOOT" ] || die "SYSTEM==BOOT"
BOOT_SIZE=$(wc -c < "$BOOT_IMG"); SYS_SIZE=$(wc -c < "$SYSTEM_IMG")
[ "$BOOT_SIZE" -le 29360128 ] || die "boot $BOOT_SIZE > partisi BOOT 29360128"
[ "$SYS_SIZE" -eq "$SYSTEM_SIZE_BYTES" ] || die "system.img $SYS_SIZE != partisi SYSTEM $SYSTEM_SIZE_BYTES"
BOOT_SHA=$(sha256sum "$BOOT_IMG" | cut -d' ' -f1)
SYS_SHA=$(sha256sum "$SYSTEM_IMG" | cut -d' ' -f1)
EXPECT=${EXPECT_BOOT_SHA256:-5a936eaa41c2c087e0420ef46a61e369b86008c1633f51a58ddaa29a4981b6c3}
if [ "$BOOT_SHA" != "$EXPECT" ] && [ "${ALLOW_NONFINAL:-0}" != 1 ]; then
  die "boot sha $BOOT_SHA != $EXPECT"
fi
# Anti-duplikat / terlarang di manifest (hash superseded, lihat audit bundle 0330)
if grep -Eiq '45425cc4|9b1d501e|ddba7428|4b4ba2b0|adb_keys|open.?camera|baidu' "$MANIFEST_TSV"; then
  die "manifest memuat item terlarang/superseded"
fi
grep -q 'a33a0d09' "$MANIFEST_TSV" || die "manifest tanpa brightness jar a33a0d09"
grep -q 'ab6c7c2b' "$MANIFEST_TSV" || die "manifest tanpa BT policy ab6c7c2b"
grep -q '52d4f30f' "$MANIFEST_TSV" || die "manifest tanpa cleanlog 52d4f30f"
grep -q '2a750a6e' "$MANIFEST_TSV" || die "manifest tanpa perf rc 2a750a6e"
OUT=${OUT_ZIP:-magicos8-zeroflte-clean-PRIVATE.zip}
WORK=$(mktemp -d); trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/META-INF/com/google/android" "$WORK/META-INF/com/magicos8" "$WORK/payload"
cp "$UPDATE_BINARY" "$WORK/META-INF/com/google/android/update-binary"
cp "$MANIFEST_TSV" "$WORK/META-INF/com/magicos8/manifest.tsv"
cp "$SYSTEM_IMG" "$WORK/payload/system.img"
cp "$BOOT_IMG" "$WORK/payload/boot.img"
printf '%s  payload/system.img\n%s  payload/boot.img\n' "$SYS_SHA" "$BOOT_SHA" > "$WORK/payload/SHA256SUMS"
cat > "$WORK/META-INF/com/magicos8/verify.sh" <<EOF
#!/sbin/sh
# Gate sebelum mutasi apa pun. Gagal = exit !=0 = abort, nol byte ditulis.
set -u
dev=\$(getprop ro.product.device); prod=\$(getprop ro.build.product)
case "\$dev/\$prod" in *zeroflte*) ;; *) echo "BUKAN zeroflte: \$dev/\$prod"; exit 1;; esac
[ -b "$BY_NAME_SYSTEM" ] || { echo "SYSTEM by-name absen"; exit 1; }
[ -b "$BY_NAME_BOOT" ] || { echo "BOOT by-name absen"; exit 1; }
sz=\$(blockdev --getsize64 "$BY_NAME_SYSTEM" 2>/dev/null || echo 0)
[ "\$sz" = "$SYSTEM_SIZE_BYTES" ] || { echo "ukuran SYSTEM \$sz != $SYSTEM_SIZE_BYTES"; exit 1; }
szb=\$(blockdev --getsize64 "$BY_NAME_BOOT" 2>/dev/null || echo 0)
[ "\$szb" = "29360128" ] || { echo "ukuran BOOT \$szb != 29360128"; exit 1; }
# Marker backup pra-test: dibuat koordinator SESUDAH backup BOOT+SYSTEM+DATA
# terverifikasi di laptop (2 tempat). Tanpa marker = jangan install/wipe.
[ -f /data/media/0/.magicos8_backup_verified ] || { echo "marker backup absen"; exit 1; }
cap=\$(cat /sys/class/power_supply/battery/capacity 2>/dev/null || echo 0)
[ "\$cap" -ge 50 ] 2>/dev/null || { echo "baterai \$cap <50"; exit 1; }
echo VERIFY_OK; exit 0
EOF
cat > "$WORK/META-INF/com/google/android/updater-script" <<EOF
ui_print("MagicOS8 zeroflte clean-install PRIBADI - jangan publish");
ui_print("Tulis hanya SYSTEM+BOOT. EFS/PARAM/modem/recovery tidak disentuh.");
package_extract_file("META-INF/com/magicos8/verify.sh", "/tmp/verify.sh");
assert(run_program("/sbin/sh", "/tmp/verify.sh") == 0);
ui_print("Gate lolos, menulis SYSTEM...");
package_extract_file("payload/system.img", "$BY_NAME_SYSTEM");
ui_print("Menulis BOOT (BakaSU)...");
package_extract_file("payload/boot.img", "$BY_NAME_BOOT");
package_extract_file("META-INF/com/magicos8/readback.sh", "/tmp/readback.sh");
assert(run_program("/sbin/sh", "/tmp/readback.sh") == 0);
ui_print("Readback hash cocok. JANGAN reboot dulu.");
ui_print("WAJIB: TWRP > Wipe > Format Data + cache, lalu reboot manual.");
ui_print("QC first-boot sesuai README-PRIVATE.txt. Rollback = restore backup pra-test.");
EOF
cat > "$WORK/META-INF/com/magicos8/readback.sh" <<EOF2
#!/sbin/sh
# Readback sesudah tulis, sebelum wipe. Beda hash = exit 1, jangan wipe/reboot.
b=\$(head -c $BOOT_SIZE "$BY_NAME_BOOT" | sha256sum | cut -d' ' -f1)
[ "\$b" = "$BOOT_SHA" ] || { echo "BOOT readback beda: \$b"; exit 1; }
s=\$(sha256sum "$BY_NAME_SYSTEM" | cut -d' ' -f1)
[ "\$s" = "$SYS_SHA" ] || { echo "SYSTEM readback beda: \$s"; exit 1; }
echo READBACK_OK; exit 0
EOF2
cat > "$WORK/README-PRIVATE.txt" <<EOF
MagicOS 8 Galaxy S6 zeroflte clean-install — PRIBADI, JANGAN PUBLISH.
system.img sha256 $SYS_SHA ($SYS_SIZE B)
boot.img   sha256 $BOOT_SHA ($BOOT_SIZE B) BakaSU Permissive (keputusan Valentina)
Urutan: backup BOOT+SYSTEM+DATA terverifikasi 2 tempat -> marker
/data/media/0/.magicos8_backup_verified -> flash zip ini di TWRP ->
Format Data + cache di TWRP GUI -> reboot manual -> QC first-boot.
EFS jangan disentuh. Rollback: restore backup pra-test di TWRP.
Known-issue: lihat audit/AGENT_BUNDLE_ZIP_20261219_0330.md (kamera donor
PARTIAL/FAIL preview+JPEG, tether parkir tanpa SIM, button persist PARTIAL).
Manager ReSukiSU diinstall manual sesudah first-boot sehat, bukan dari zip.
EOF
[ "${ALLOW_NONFINAL:-0}" = 1 ] && echo "SIM_NONFINAL=1" >> "$WORK/README-PRIVATE.txt"
rm -f "$OUT"
(cd "$WORK" && zip -r -q -1 "$OUT" . ) || die "zip gagal (perlu zip64 utk payload besar)"
# zip dibuat di WORK; pindahkan keluar bila OUT relatif
case "$OUT" in /*) ;; *) mv "$WORK/$OUT" "./$OUT";; esac
sha256sum "$OUT"; ls -l "$OUT"; echo BUNDLE_BUILD_OK
