#!/system/bin/sh
# Rollback: unmount active binds, then mark module disabled. Reboot for a clean boot state.
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_cam_fence.log
log() { echo "$(date '+%m-%d %H:%M:%S') restore: $*" >> "$LOG"; }
log "start"
rcall=0
for f in libexynoscamera3.so libexynoscamera.so libexynoscamera_shim.so; do
  dst=/system/vendor/lib/$f
  if grep -q " $dst " /proc/mounts; then
    umount "$dst" 2>>"$LOG" && log "unmounted $f" || { log "umount $f FAILED"; rcall=1; }
  else
    log "$f not mounted"
  fi
done
touch "$MODDIR/disable"
sync
if [ "$rcall" = "0" ]; then log "disabled module; originals active; reboot recommended"; else log "disabled module; some umounts FAILED; reboot to restore"; fi
