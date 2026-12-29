#!/system/bin/sh
# Clean-install default for HONOR Camera full-screen photo:
# persist_forever|full_screen_info=1 in /data/user/0/com.hihonor.camera/shared_prefs/preferences.xml
# Runs once per clean install. Creates the camera preferences XML before first launch when
# possible, or patches the existing XML. After the marker exists, never touches the setting.

MODDIR=${0%/*}
LOG=/data/local/tmp/s6_cam_fullscreen.log
APP=com.hihonor.camera
DATA_BASE=/data/user/0
PKG_DATA=$DATA_BASE/$APP
PREF_DIR=$PKG_DATA/shared_prefs
PREF=$PREF_DIR/preferences.xml
MARKER=/data/adb/s6_cam_fullscreen.applied
KEY='persist_forever|full_screen_info'
CTX='u:object_r:privapp_data_file:s0:c512,c768'
TMP="$PREF.tmp.$$"

log() {
  echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$LOG"
  SZ=$(wc -c < "$LOG" 2>/dev/null)
  if [ "${SZ:-0}" -gt 65536 ]; then
    tail -n 200 "$LOG" > "$LOG.tmp" 2>/dev/null && mv -f "$LOG.tmp" "$LOG" 2>/dev/null
  fi
}

[ -f "$MARKER" ] && exit 0

i=0
while [ "$(getprop sys.boot_completed)" != "1" ]; do
  sleep 2
  i=$((i + 1))
  if [ "$i" -ge 900 ]; then log "timeout waiting boot_completed"; exit 0; fi
done
sleep 2

UID_CAM=""
i=0
while [ -z "$UID_CAM" ]; do
  UID_CAM=$(pm list packages -U "$APP" 2>/dev/null | awk -v p="package:$APP" '$1 == p { print $2; exit }')
  UID_CAM=${UID_CAM#uid:}
  case "$UID_CAM" in ''|*[!0-9]*) UID_CAM="" ;; esac
  if [ -n "$UID_CAM" ]; then break; fi
  sleep 2
  i=$((i + 1))
  if [ "$i" -ge 300 ]; then log "timeout waiting uid for $APP"; exit 0; fi
done

i=0
while :; do
  mkdir -p "$PKG_DATA" "$PREF_DIR" 2>>"$LOG"
  [ -d "$PREF_DIR" ] && break
  sleep 2
  i=$((i + 1))
  if [ $((i % 30)) -eq 0 ]; then log "waiting CE data $PREF_DIR ($i)"; fi
  if [ "$i" -ge 1800 ]; then log "timeout waiting CE data $PREF_DIR"; exit 0; fi
done

log "start uid=$UID_CAM pref=$PREF"
chown "$UID_CAM:$UID_CAM" "$PKG_DATA" "$PREF_DIR" 2>>"$LOG"
chmod 0700 "$PKG_DATA" 2>>"$LOG"
chmod 0771 "$PREF_DIR" 2>>"$LOG"
chcon "$CTX" "$PKG_DATA" "$PREF_DIR" 2>>"$LOG"

if [ -f "$PREF" ] && grep -q "name=\"$KEY\">1</string>" "$PREF" 2>/dev/null; then
  log "existing value already 1"
else
  if [ -f "$PREF" ]; then
    awk -v key="$KEY" '
      BEGIN { done=0 }
      {
        if (index($0, "name=\"" key "\"") > 0) {
          print "    <string name=\"" key "\">1</string>"
          done=1
          next
        }
        if (index($0, "</map>") > 0 && !done) {
          print "    <string name=\"" key "\">1</string>"
          done=1
        }
        print
      }
      END { if (!done) exit 3 }
    ' "$PREF" > "$TMP" 2>>"$LOG" || { rm -f "$TMP" 2>/dev/null; log "FAIL patch existing prefs xml"; exit 0; }
  else
    cat > "$TMP" <<'EOF'
<?xml version='1.0' encoding='utf-8' standalone='yes' ?>
<map>
    <string name="persist_forever|full_screen_info">1</string>
</map>
EOF
  fi
  chown "$UID_CAM:$UID_CAM" "$TMP" 2>>"$LOG"
  chmod 0660 "$TMP" 2>>"$LOG"
  chcon "$CTX" "$TMP" 2>>"$LOG"
  mv -f "$TMP" "$PREF" 2>>"$LOG" || { log "FAIL mv prefs"; exit 0; }
  log "pref written full_screen_info=1"
fi

chown "$UID_CAM:$UID_CAM" "$PREF" 2>>"$LOG"
chmod 0660 "$PREF" 2>>"$LOG"
chcon "$CTX" "$PREF" 2>>"$LOG"

LINE=$(grep "name=\"$KEY\"" "$PREF" 2>/dev/null | head -1)
STAT=$(ls -lZ "$PREF" 2>/dev/null)
log "verify line=$LINE stat=$STAT"
if echo "$LINE" | grep -q "name=\"$KEY\">1</string>"; then
  touch "$MARKER" 2>>"$LOG"
  log "RESULT=PASS marker=$MARKER"
else
  log "RESULT=FAIL value not 1; will retry next boot"
fi
exit 0
