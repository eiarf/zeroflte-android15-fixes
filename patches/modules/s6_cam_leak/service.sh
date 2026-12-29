#!/system/bin/sh
# Reclaim leaked dmabuf fds held by vendor.camera-provider-2-5.
# Root cause (2026-12-27): every camera session leaves ~14-22 dmabuf fds in the
# provider process (plus orphaned ION buffers). They are invisible to lmkd.
# Closing the provider releases every fd; init restarts it in ~1s and
# cameraserver re-discovers it. Act only after the camera app has been absent
# for an uninterrupted ~2.0 s dwell, never during an active session.

MODDIR=${0%/*}
LOG=/data/local/tmp/s6_cam_leak.log
SERVICE=vendor.camera-provider-2-5
PIDPROP=init.svc_debug_pid.$SERVICE
SVCPROP=init.svc.$SERVICE
APP=com.hihonor.camera
THRESH=1

log() {
  echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "$LOG"
  SZ=$(wc -c < "$LOG" 2>/dev/null)
  if [ "${SZ:-0}" -gt 65536 ]; then
    tail -n 200 "$LOG" > "$LOG.tmp" 2>/dev/null && mv -f "$LOG.tmp" "$LOG" 2>/dev/null
  fi
}

db_count() {
  P=$1
  if [ -z "$P" ]; then echo 0; return; fi
  ls -l "/proc/$P/fd" 2>/dev/null | grep -c 'dmabuf'
}

app_pid() {
  /system/bin/pidof "$APP" 2>/dev/null
}

while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 2; done
sleep 3
P=$(getprop "$PIDPROP")
log "start provider_pid=$P svc=$(getprop "$SVCPROP") db=$(db_count "$P")"

while true; do
  A=$(app_pid)
  P=$(getprop "$PIDPROP")
  DB=$(db_count "$P")
  if [ -z "$A" ] && [ -n "$P" ] && [ "${DB:-0}" -ge "$THRESH" ] && [ "$(getprop "$SVCPROP")" = "running" ]; then
    # Absent-dwell gate: camera app must remain absent and provider pid stable.
    sleep 0.8
    if [ -n "$(app_pid)" ]; then sleep 1; continue; fi
    P1=$(getprop "$PIDPROP")
    if [ -z "$P1" ] || [ "$P1" != "$P" ]; then continue; fi
    sleep 0.7
    if [ -n "$(app_pid)" ]; then sleep 1; continue; fi
    P2=$(getprop "$PIDPROP")
    if [ -z "$P2" ] || [ "$P2" != "$P" ]; then continue; fi
    DB2=$(db_count "$P2")
    if [ "${DB2:-0}" -lt "$THRESH" ]; then sleep 1; continue; fi
    if [ -n "$(app_pid)" ]; then sleep 1; continue; fi
    log "reclaim pid=$P db=$DB / $DB2 -> restart $SERVICE"
    setprop ctl.restart "$SERVICE"
    i=0
    NEW=""
    while [ $i -lt 24 ]; do
      sleep 0.5
      N=$(getprop "$PIDPROP")
      if [ -n "$N" ] && [ "$N" != "$P" ] && [ "$(getprop "$SVCPROP")" = "running" ]; then
        NEW=$N
        break
      fi
      i=$((i + 1))
    done
    sleep 1
    NEW2=$(getprop "$PIDPROP")
    log "reclaim done old=$P new=$NEW2 svc=$(getprop "$SVCPROP") db=$(db_count "$NEW2") waited=$i"
    sleep 2
  fi
  sleep 1.5
done
