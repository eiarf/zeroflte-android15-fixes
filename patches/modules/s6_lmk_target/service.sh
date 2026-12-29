#!/system/bin/sh
# Keep lmkd target with first level 0:0 so lmkd never kills adj<=0 processes (camera/system_server).
# Re-applies after boot and whenever ActivityManager/lmkd resets sys.lmk.minfree_levels.
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_lmk_target.log
DEX=/data/local/tmp/lmkfix.dex
TARGET='0:0,23040:100,27648:200,32256:250,55296:900,80640:950'
ARGS='0:0 23040:100 27648:200 32256:250 55296:900 80640:950'

log() {
  echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$LOG"
  SZ=$(wc -c < "$LOG" 2>/dev/null)
  if [ "${SZ:-0}" -gt 65536 ]; then
    tail -n 200 "$LOG" > "$LOG.tmp" 2>/dev/null && mv -f "$LOG.tmp" "$LOG" 2>/dev/null
  fi
}

cp -f "$MODDIR/lmkfix.dex" "$DEX" 2>>"$LOG"
chmod 644 "$DEX" 2>>"$LOG"
chown 0:0 "$DEX" 2>>"$LOG"

while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 2; done
log "boot_completed=1 lmkd=$(pidof lmkd) cur=$(getprop sys.lmk.minfree_levels)"

send_target() {
  OUT=$(CLASSPATH="$DEX" app_process /system/bin com.lmkfix.LmkTarget $ARGS 2>&1)
  RC=$?
  log "send rc=$RC out=$OUT cur=$(getprop sys.lmk.minfree_levels)"
}

# initial convergence (lmkd may not be ready at very early boot; rate limit is 1s)
sleep 3
i=0
while [ $i -lt 15 ]; do
  CUR=$(getprop sys.lmk.minfree_levels)
  [ "$CUR" = "$TARGET" ] && break
  send_target
  sleep 2
  i=$((i + 1))
done
log "initial done cur=$(getprop sys.lmk.minfree_levels) tries=$i"

# steady watch: framework/AM can reset the target; restore within one poll interval
while true; do
  CUR=$(getprop sys.lmk.minfree_levels)
  if [ "$CUR" != "$TARGET" ]; then
    log "drift cur=$CUR -> reapply"
    send_target
    sleep 2
    CUR=$(getprop sys.lmk.minfree_levels)
    if [ "$CUR" != "$TARGET" ]; then
      send_target
      sleep 2
    fi
  fi
  sleep 15
done
