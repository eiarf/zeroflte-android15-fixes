#!/system/bin/sh
MODDIR=${0%/*}
LOG=/data/local/tmp/haware_allow.log
TMP=/data/local/tmp
HELPER="$TMP/haware_helper.sh"
DEX="$TMP/haware-allow.dex"

log() { echo "$(date '+%Y-%m-%d %H:%M:%S') svc: $*" >> "$LOG"; }

# /data/adb mode 0700 root -> salin ke /data/local/tmp agar terbaca uid 1000
cp -f "$MODDIR/helper.sh" "$HELPER" 2>>"$LOG"
cp -f "$MODDIR/haware-allow.dex" "$DEX" 2>>"$LOG"
chmod 755 "$HELPER" 2>>"$LOG"
chmod 644 "$DEX" 2>>"$LOG"
chown 0:0 "$HELPER" "$DEX" 2>>"$LOG"
log "copy helper/dex selesai"

while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 2; done
log "boot_completed, mulai allow"

run_attempt() {
    log "attempt $1 mulai"
    su 1000 sh "$HELPER" >> "$LOG" 2>&1
    log "attempt $1 selesai rc=$?"
}

sleep 5;  run_attempt 1
sleep 15; run_attempt 2
sleep 40; run_attempt 3
