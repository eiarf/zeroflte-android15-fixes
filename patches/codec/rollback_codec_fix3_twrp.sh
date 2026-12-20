#!/sbin/sh
# Rollback codec FIX3: pulihkan rc/xml/policy/build.prop persis backup.
# Tree donor TIDAK di-rollback file-per-file (identik donor); tree_before.sha256 di backup.
# TIDAK reboot.
set -u
S=/system_root/system
V=$S/vendor
BK=/data/rc_backup_codec_fix3_20261218
fail(){ echo "GATE_FAIL $1"; exit 1; }
sha(){ sha256sum "$1" 2>/dev/null | cut -d' ' -f1; }
mount /system_root 2>/dev/null || true
mount /data 2>/dev/null || true
[ -f "$BK/state.txt" ] || fail backup_missing
mount -o remount,rw /system_root || fail remount_rw
restore(){
  f="$1"; label="$2"; b="$BK/$(echo $f | tr / _)"
  if grep -q "^EXIST $f " "$BK/state.txt"; then
    [ -f "$b" ] || fail backup_file_missing
    cat "$b" > "$f" || fail restore_write
    chown 0:0 "$f"; chmod 0644 "$f"; chcon "$label" "$f" || fail restore_chcon
    want=$(grep "^EXIST $f " "$BK/state.txt" | awk '{print $3}')
    [ "$(sha $f)" = "$want" ] || fail restore_sha
  else
    rm -f "$f"
  fi
}
restore "$S/etc/init/media.swcodec.rc" u:object_r:system_file:s0
restore "$S/etc/vintf/manifest/manifest_media_c2_software.xml" u:object_r:system_file:s0
restore "$V/etc/seccomp_policy/mediaswcodec.policy" u:object_r:vendor_configs_file:s0
restore "$S/build.prop" u:object_r:system_file:s0
sync
mv "$BK" "$BK.rolledback" || fail mv_backup
echo CODEC_FIX3_ROLLBACK_OK
