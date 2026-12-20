#!/sbin/sh
# Codec FIX3 TWRP: jalur ION heapmask sempit (BLOB poolmask sudah gagal di device).
# Restore tree swcodec donor utuh + rc/manifest/policy + build.prop:
#   debug.stagefright.c2-poolmask=0xf50000 (ION, bit BLOB dibuang)
#   ro.com.android.media.swcodec.ion.heapmask=1 (system heap saja, bit0)
#   ro.com.android.media.swcodec.ion.flags=0
#   ro.com.android.media.swcodec.ion.align=0
# Stub IComponentStore/default TIDAK disentuh. iAware/AGP/usb_dialog tidak disentuh.
# TIDAK reboot. Push payload/* ke /tmp/codec_fix3/ dulu (6 file).
# Gate gagal = STOP sebelum tulis. Backup /data/rc_backup_codec_fix3_20261218
set -u
S=/system_root/system
V=$S/vendor
P=/tmp/codec_fix3
BK=/data/rc_backup_codec_fix3_20261218
TREE=$S/apex/com.android.media.swcodec
fail(){ echo "GATE_FAIL $1"; exit 1; }
sha(){ sha256sum "$1" 2>/dev/null | cut -d' ' -f1; }
[ "$(sha $P/swcodec_tree.tar.gz)" = 94e58b8813dfe6b550606a687776c3fb633308aed7ce2c4cf6e359da08c27fc0 ] || fail tar_sha
[ "$(sha $P/swcodec_tree.sha256)" = 87f65f5483a4336a10394f79e7506bd20484098a8c0157d49af14c212b568c96 ] || fail manifest_sha
[ "$(sha $P/media.swcodec.rc)" = 2940bfccf963726933205fee7557c7caa46ee43f459fe9d3d4104f730ff0a5f0 ] || fail rc_sha
[ "$(sha $P/manifest_media_c2_software.xml)" = f0f1200643774e9d3e5cadd78a9266c26a48612f1688bf157dfbd9b57af6e9ca ] || fail xml_sha
[ "$(sha $P/mediaswcodec.policy)" = 2f3df73257f027d94bbb7b352640f01787483de6bd2f90d427cb47df85eb81e1 ] || fail policy_sha
[ "$(sha $P/media_codecs.xml)" = 175cd2d050d6808fff576cfe10ee8fcacfaca629e8d9c6287c9992247a7ca606 ] || fail codecs_xml_sha
mount /system_root 2>/dev/null || true
mount /data 2>/dev/null || true
[ -d "$TREE/bin" ] || fail tree_missing_salah_mount
[ -d "$V/etc/seccomp_policy" ] || fail vendor_seccomp_missing
[ ! -e "$BK" ] || fail backup_exists_anti_rerun
# staging + verifikasi isi tar terhadap manifest donor (126 file)
rm -rf /tmp/codec_fix3_stage; mkdir -p /tmp/codec_fix3_stage || fail mkdir_stage
tar -xzf $P/swcodec_tree.tar.gz -C /tmp/codec_fix3_stage || fail untar
(cd /tmp/codec_fix3_stage/com.android.media.swcodec && sha256sum -c $P/swcodec_tree.sha256 > /tmp/codec_fix3_stage/check.txt 2>&1) || fail tree_manifest_check
grep -c ': OK' /tmp/codec_fix3_stage/check.txt | grep -q '^126$' || fail tree_manifest_count
mkdir -p "$BK" || fail mkdir_backup
for f in "$S/etc/init/media.swcodec.rc" "$S/etc/vintf/manifest/manifest_media_c2_software.xml" "$V/etc/seccomp_policy/mediaswcodec.policy" "$S/build.prop"; do
  if [ -e "$f" ]; then cp -a "$f" "$BK/$(echo $f | tr / _)" || fail backup_cp; echo "EXIST $f $(sha $f)" >> "$BK/state.txt";
  else echo "ABSENT $f" >> "$BK/state.txt"; fi
  ls -lZ "$f" >> "$BK/label_before.txt" 2>&1
done
(cd "$TREE" && find . -type f -exec sha256sum {} + | sort -k2) > "$BK/tree_before.sha256" 2>/dev/null
cp -a "$TREE/etc" "$BK/tree_etc_before" 2>/dev/null || true
cp -a "$TREE/bin" "$BK/tree_bin_before" 2>/dev/null || true
# catat heap ION bila debugfs kebaca di TWRP (bukti heap id, tidak gate)
ls /sys/kernel/debug/ion/heaps > "$BK/ion_heaps_twrp.txt" 2>&1 || true
mount -o remount,rw /system_root || fail remount_rw
# 1) tree flattened donor utuh
cp -a /tmp/codec_fix3_stage/com.android.media.swcodec/. "$TREE/" || fail cp_tree
chmod 0755 "$TREE/bin/mediaswcodec" || fail chmod_bin
chmod 0644 "$TREE"/lib64/*.so "$TREE"/etc/media_codecs.xml "$TREE"/etc/ld.config.txt 2>/dev/null
chcon u:object_r:system_file:s0 "$TREE/bin/mediaswcodec" || fail chcon_bin
find "$TREE" -type f -exec chcon u:object_r:system_file:s0 {} + 2>/dev/null || true
# 2) rc service
cat $P/media.swcodec.rc > "$S/etc/init/media.swcodec.rc" || fail write_rc
chown 0:0 "$S/etc/init/media.swcodec.rc"; chmod 0644 "$S/etc/init/media.swcodec.rc"
chcon u:object_r:system_file:s0 "$S/etc/init/media.swcodec.rc" || fail chcon_rc
# 3) manifest software
cat $P/manifest_media_c2_software.xml > "$S/etc/vintf/manifest/manifest_media_c2_software.xml" || fail write_xml
chown 0:0 "$S/etc/vintf/manifest/manifest_media_c2_software.xml"; chmod 0644 "$S/etc/vintf/manifest/manifest_media_c2_software.xml"
chcon u:object_r:system_file:s0 "$S/etc/vintf/manifest/manifest_media_c2_software.xml" || fail chcon_xml
# 4) seccomp policy vendor (tambahan; utama di APEX tree)
cat $P/mediaswcodec.policy > "$V/etc/seccomp_policy/mediaswcodec.policy" || fail write_policy
chown 0:0 "$V/etc/seccomp_policy/mediaswcodec.policy"; chmod 0644 "$V/etc/seccomp_policy/mediaswcodec.policy"
chcon u:object_r:vendor_configs_file:s0 "$V/etc/seccomp_policy/mediaswcodec.policy" || fail chcon_policy
# 5) build.prop: poolmask ION + heapmask sempit ro.* (dibaca sebelum boot)
grep -v -e '^debug.stagefright.c2-poolmask=' \
        -e '^ro.com.android.media.swcodec.ion.heapmask=' \
        -e '^ro.com.android.media.swcodec.ion.flags=' \
        -e '^ro.com.android.media.swcodec.ion.align=' \
        "$S/build.prop" > /tmp/build.prop.fix3 || fail prop_filter
{
  echo 'debug.stagefright.c2-poolmask=0xf50000'
  echo 'ro.com.android.media.swcodec.ion.heapmask=1'
  echo 'ro.com.android.media.swcodec.ion.flags=0'
  echo 'ro.com.android.media.swcodec.ion.align=0'
} >> /tmp/build.prop.fix3
cat /tmp/build.prop.fix3 > "$S/build.prop" || fail write_prop
chown 0:0 "$S/build.prop"; chmod 0644 "$S/build.prop"
chcon u:object_r:system_file:s0 "$S/build.prop" || fail chcon_prop
sync
# gate sesudah
[ "$(sha $TREE/bin/mediaswcodec)" = 425cae8ad615c3701c01ed65d6b0e5a4aabf69f3779f3317effc4f076586eca0 ] || fail bin_sha_after
[ "$(sha $TREE/lib64/libcodec2_soft_opusdec.so)" = 49ea58901dba07dc09984dc8a8fce3f8cc2b378318d3e51ae10a3089ff2f1b98 ] || fail opus_sha_after
[ "$(sha $TREE/lib64/libcodec2_soft_rawdec.so)" = 78f6a2003d6b5d934ecdeecf3536761121bfc2c18357f5ede15d592dc3a5d710 ] || fail raw_sha_after
[ "$(sha $TREE/etc/media_codecs.xml)" = 175cd2d050d6808fff576cfe10ee8fcacfaca629e8d9c6287c9992247a7ca606 ] || fail codecs_xml_after
ls -lZ "$TREE/bin/mediaswcodec" "$S/etc/init/media.swcodec.rc" "$V/etc/seccomp_policy/mediaswcodec.policy" "$S/build.prop" | tee "$BK/label_after.txt"
grep -q 'vendor_configs_file' "$BK/label_after.txt" || fail label_policy
grep -q '^debug.stagefright.c2-poolmask=0xf50000$' "$S/build.prop" || fail prop_poolmask_after
grep -q '^ro.com.android.media.swcodec.ion.heapmask=1$' "$S/build.prop" || fail prop_heapmask_after
grep -q '^ro.com.android.media.swcodec.ion.flags=0$' "$S/build.prop" || fail prop_flags_after
grep -q '^ro.com.android.media.swcodec.ion.align=0$' "$S/build.prop" || fail prop_align_after
[ "$(grep -c '^debug.stagefright.c2-poolmask=' "$S/build.prop")" = 1 ] || fail prop_poolmask_count
echo CODEC_FIX3_INSTALL_OK
