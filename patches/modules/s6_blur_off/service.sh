#!/system/bin/sh
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_blur_off.log
RP=/data/adb/ksu/bin/resetprop
log() { echo "$(date '+%m-%d %H:%M:%S') service: $*" >> "$LOG"; }

if [ ! -x "$RP" ]; then
    log "resetprop missing"
    exit 0
fi
while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 2; done
sleep 5
$RP ro.surface_flinger.supports_background_blur false
$RP magic_agp_window_blur_effect_enable 0
$RP magic_agp_window_blur_sched_enable 0
log "after boot: ro.surface_flinger.supports_background_blur=$(getprop ro.surface_flinger.supports_background_blur) effect=$(getprop magic_agp_window_blur_effect_enable) sched=$(getprop magic_agp_window_blur_sched_enable)"
sleep 20
$RP magic_agp_window_blur_effect_enable 0
$RP magic_agp_window_blur_sched_enable 0
log "recheck +20s: effect=$(getprop magic_agp_window_blur_effect_enable) sched=$(getprop magic_agp_window_blur_sched_enable)"
