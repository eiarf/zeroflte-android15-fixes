#!/sbin/sh
# MagicOS8 S6 brightdisp3 tier TWRP permanen. TIDAK reboot.
# Usage di TWRP: sh /data/local/tmp/brightdisp3_twrp.sh <mode>
#   diag            read-only inventaris + label + sqlite3?
#   install         rc lampu tombol (write touchkey boot+boot_completed,
#                   label vendor_configs_file TERBUKTI zz lain) +
#                   qemu.hw.mainkeys=1 vendor build.prop (nav physical) +
#                   rename display_settings.xml + seed settings.db
#                   (manual124/adj0/button-1/gesture0/immersive) bila sqlite3
#   install-panel   install + rc tulis panel 213 saat boot_completed.
#                   INTERIM hanya bila test-sweep slope skala10000/kunci:
#                   usable sampai framework ganti brightness lagi.
#                   Fix akar = RRO mapping/RRO cutout vs Honor / patch
#                   HwNormalized (Tier3, bukan script ini, jangan klaim).
#   rollback        pulihkan build.prop/display_settings/settings.db exact
#                   sha+label dari backup, hapus rc. settings.db restore
#                   menimpa perubahan setting sesudah install: sadari.
set -u
MODE="${1:-diag}"
S=/system_root/system
V=$S/vendor
BK=/data/rc_backup_brightdisp3_20261218
RC=$V/etc/init/zz_s6_brightdisp3.rc
fail(){ echo "GATE_FAIL $1"; exit 1; }
sha(){ sha256sum "$1" 2>/dev/null | cut -d' ' -f1; }
label(){ ls -lZ "$1" 2>/dev/null | awk '{print $5}'; }
mount /system_root 2>/dev/null || true
mount /data 2>/dev/null || true

diag() {
  for d in /sys/class/backlight/*; do
    [ -d "$d" ] && echo "$d brightness=$(cat $d/brightness 2>/dev/null) max=$(cat $d/max_brightness 2>/dev/null)"
  done
  ls -lZ /sys/class/sec/sec_touchkey/brightness $RC 2>&1
  echo "== zz rc pembanding label (harap vendor_configs_file) =="
  ls -lZ $V/etc/init/zz_*.rc 2>&1
  echo "== build.prop mainkeys =="
  grep -n 'qemu.hw.mainkeys' $V/build.prop $S/build.prop 2>/dev/null; ls -lZ $V/build.prop $S/build.prop 2>&1
  echo "== overlay cutout/navbar apk =="
  find $S/product/overlay $V/overlay $S/app $S/product/app -maxdepth 2 \
    \( -iname '*cutout*' -o -iname '*navbar*' -o -iname '*navigation*' \) 2>/dev/null | head -n 30
  ls -lZ /data/system/display_settings.xml /data/system/users/0/settings.db 2>&1
  cat /data/system/display_settings.xml 2>/dev/null
  grep -iE 'cutout|navbar' /data/system/overlays.xml 2>/dev/null | head -n 20
  command -v sqlite3 || echo "sqlite3 TIDAK ada"
  echo DIAG_TWRP_OK
}

install_common() {
  [ -d /data/system ] || fail data_tidak_termount
  [ -d "$V/etc/init" ] || fail vendor_init_absen
  [ ! -e "$BK" ] || fail backup_exists_anti_rerun
  mkdir -p "$BK" || fail mkdir_backup
  for f in "$V/build.prop" /data/system/display_settings.xml \
           /data/system/users/0/settings.db "$RC"; do
    if [ -e "$f" ]; then
      cp -a "$f" "$BK/$(basename $f).before" || fail backup_cp_$f
      echo "EXIST $f $(sha $f) $(label $f)" >> "$BK/state.txt"
    else echo "ABSENT $f - -" >> "$BK/state.txt"; fi
  done
  cat "$BK/state.txt"
  # 1) rc lampu tombol permanen (+panel interim bila diminta)
  {
    echo "# brightdisp3: lampu kapasitif S6 selalu nyala screen-on"
    echo "on boot"
    echo "    write /sys/class/sec/sec_touchkey/brightness 1"
    echo "on property:sys.boot_completed=1"
    echo "    write /sys/class/sec/sec_touchkey/brightness 1"
    if [ "$MODE" = "install-panel" ]; then
      echo "    write /sys/class/backlight/panel/brightness 213"
    fi
  } > "$RC" || fail write_rc
  chmod 644 "$RC"
  chcon u:object_r:vendor_configs_file:s0 "$RC" || fail chcon_rc
  ls -lZ "$RC"; sha256sum "$RC"
  # 2) nav physical-only permanen: PhoneWindowManager qemu.hw.mainkeys=1
  if grep -q '^qemu.hw.mainkeys=' "$V/build.prop" 2>/dev/null; then
    echo "mainkeys sudah ada: $(grep '^qemu.hw.mainkeys=' $V/build.prop)"
  else
    echo "qemu.hw.mainkeys=1" >> "$V/build.prop" || fail append_buildprop
    echo "mainkeys ditambah vendor/build.prop"
  fi
  grep -n 'qemu.hw.mainkeys' "$V/build.prop"; ls -lZ "$V/build.prop"
  # 3) offset: reset forced display persisten (rename, reversible)
  if [ -e /data/system/display_settings.xml ]; then
    mv /data/system/display_settings.xml \
       /data/system/display_settings.xml.brightdisp3bak || fail rename_display
    echo "display_settings.xml renamed"
  fi
  # 4) seed settings hanya bila sqlite3 benar ada
  DB=/data/system/users/0/settings.db
  if command -v sqlite3 >/dev/null 2>&1 && [ -e "$DB" ]; then
    sqlite3 "$DB" "INSERT OR REPLACE INTO system(name,value) VALUES
      ('screen_brightness_mode','0'),('screen_brightness','124'),
      ('screen_auto_brightness_adj','0.0'),('button_key_light','-1');
      INSERT OR REPLACE INTO secure(name,value) VALUES
      ('secure_gesture_navigation','0'),
      ('secure_gesture_navigation_horizontalswitch','0'),
      ('reduce_bright_colors_activated','0');
      INSERT OR REPLACE INTO global(name,value) VALUES
      ('policy_control','immersive.navigation=*');" || fail sqlite_seed
    sqlite3 "$DB" "SELECT 'system',name,value FROM system WHERE name IN
      ('screen_brightness','screen_brightness_mode','button_key_light');"
    ls -lZ "$DB"
  else echo "SKIP seed: sqlite3/settings.db absen, pakai fix-all Android"; fi
  sync
  echo "CATATAN cutout overlay state tetap cmd overlay Android; bar/mask"
  echo "donor tanpa noCutoutGSI = RRO cutout kosong+mask/fill false Tier3"
  echo INSTALL_TWRP_OK
}

case "$MODE" in
  diag) diag ;;
  install|install-panel) install_common ;;
  rollback)
    [ -f "$BK/state.txt" ] || fail backup_state_missing
    while read -r st f sh lb; do
      b="$BK/$(basename $f).before"
      if [ "$st" = EXIST ]; then
        cat "$b" > "$f" || fail restore_$f
        [ "$(sha $f)" = "$sh" ] || fail sha_mismatch_$f
        [ "$lb" != "-" ] && chcon "$lb" "$f" 2>/dev/null
        echo "restored $f sha OK label=$(label $f)"
      elif [ "$st" = ABSENT ]; then rm -f "$f"; echo "removed $f (ABSENT)"; fi
    done < "$BK/state.txt"
    rm -f /data/system/display_settings.xml.brightdisp3bak
    ls -lZ "$RC" "$V/build.prop" 2>&1
    sync; echo ROLLBACK_TWRP_OK ;;
  *) echo "usage: $0 diag|install|install-panel|rollback"; exit 2 ;;
esac
