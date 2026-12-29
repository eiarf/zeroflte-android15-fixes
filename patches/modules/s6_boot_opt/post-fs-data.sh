#!/system/bin/sh
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_boot_opt.log
log() { echo "$(date '+%m-%d %H:%M:%S') $*" >> "$LOG"; }
log "start"
src="$MODDIR/bpfloader_stub"
dst=/system/bin/bpfloader
if [ -f "$src" ] && [ -f "$dst" ]; then
    chmod 755 "$src" 2>>"$LOG"
    chcon u:object_r:bpfloader_exec:s0 "$src" 2>>"$LOG"
    mount --bind "$src" "$dst" 2>>"$LOG" && log "bind bpfloader ok" || log "bind bpfloader FAIL"
    grep -q ' /system/bin/bpfloader ' /proc/mounts && log "mount confirmed" || log "mount NOT in /proc/mounts"
else
    log "missing $src or $dst"
fi
log "done"
