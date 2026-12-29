#!/system/bin/sh
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_fp_sigfix.log
DST=/system/vendor/lib64/libbauthserver.so
log() { echo "$(date '+%m-%d %H:%M:%S') service: $*" >> "$LOG"; }
while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 2; done
sleep 3
log "boot verify dst=$(sha256sum "$DST" 2>/dev/null | cut -d' ' -f1) mounts=$(grep -c " $DST " /proc/mounts) fps_pid=$(getprop init.svc_debug_pid.vendor.fps_hal) fps_svc=$(getprop init.svc.vendor.fps_hal) tombstones=$(ls /data/tombstones 2>/dev/null | wc -l)"
