#!/system/bin/sh
# Rollback: unmount active bind, then mark module disabled. Reboot for clean state.
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_fp_sigfix.log
DST=/system/vendor/lib64/libbauthserver.so
log() { echo "$(date '+%m-%d %H:%M:%S') restore: $*" >> "$LOG"; }
log "start"
rcall=0
if grep -q " $DST " /proc/mounts; then
  umount "$DST" 2>>"$LOG" && log "unmounted" || { log "umount FAILED"; rcall=1; }
else
  log "not mounted"
fi
touch "$MODDIR/disable"
sync
if [ "$rcall" = "0" ]; then log "disabled module; original active; reboot recommended"; else log "disabled module; umount failed; reboot to restore"; fi
