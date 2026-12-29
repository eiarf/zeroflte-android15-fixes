#!/system/bin/sh
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_feature_trim.log
log() { echo "$(date '+%m-%d %H:%M:%S') $*" >> "$LOG"; }
log "start"
for name in heartrate consumerir; do
    case "$name" in
        heartrate) dst=/system/vendor/etc/permissions/android.hardware.sensor.heartrate.xml ;;
        consumerir) dst=/system/vendor/etc/permissions/android.hardware.consumerir.xml ;;
    esac
    src="$MODDIR/$name.xml"
    if [ -f "$src" ] && [ -f "$dst" ]; then
        chcon u:object_r:vendor_configs_file:s0 "$src" 2>>"$LOG"
        mount --bind "$src" "$dst" 2>>"$LOG" && log "bind $name ok" || log "bind $name FAIL"
    else
        log "missing $src or $dst"
    fi
done
log "done"
