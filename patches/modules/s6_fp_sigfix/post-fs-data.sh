#!/system/bin/sh
# s6_fp_sigfix v1.0: bind-mount patched libbauthserver.so over read-only
# /system/vendor/lib64/libbauthserver.so. Verifies hashes before and after.
# Patch (1 instruction at vaddr/file offset 0x2a0b0 in fp_sig_handler):
#   original: adrp x1, #0x4f000   (entry of signal-cleanup path: resets
#             sigaction 11/7/15 then calls BAuth_Control_OP op 54 + op 30;
#             op 30 dereferences stale TCI pointer -> SIGSEGV tombstone)
#   patched : b #0x2a54c          (existing tail: mov w0,#9; bl raise ->
#             HAL terminates via SIGKILL; no BAuth_Control_OP, no tombstone)
# Active-session behaviour unchanged; handler only runs on SIGBUS/SIGSEGV/SIGTERM.
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_fp_sigfix.log
DST=/system/vendor/lib64/libbauthserver.so
SRC=$MODDIR/libbauthserver.so
EXP_P=3f24cd79c7d41e96686c0bde7f829eaf74b8de390765b0f0dd8b3998162af743
EXP_O=00b97a630349ad16b36ea5a6700fc86c548dd3ec93ad533d8a7fc0a06d0cfc62
log() { echo "$(date '+%m-%d %H:%M:%S') post-fs-data: $*" >> "$LOG"; }

log "start"
if [ ! -f "$SRC" ] || [ ! -f "$DST" ]; then log "missing src or dst"; exit 0; fi
HS=$(sha256sum "$SRC" | cut -d' ' -f1)
HD=$(sha256sum "$DST" | cut -d' ' -f1)
log "src=$HS dst=$HD"
if [ "$HS" != "$EXP_P" ]; then log "source hash mismatch got=$HS"; exit 0; fi
if [ "$HD" = "$EXP_P" ]; then log "dst already patched"; exit 0; fi
if [ "$HD" != "$EXP_O" ]; then log "unexpected dst hash got=$HD"; exit 0; fi

chown 0:2000 "$SRC" 2>>"$LOG"
chmod 0644 "$SRC" 2>>"$LOG"
chcon u:object_r:vendor_file:s0 "$SRC" 2>>"$LOG"
if mount --bind "$SRC" "$DST" 2>>"$LOG"; then
  HV=$(sha256sum "$DST" | cut -d' ' -f1)
  M=$(grep -c " $DST " /proc/mounts)
  LZ=$(ls -Z "$DST" 2>/dev/null | awk '{print $1}')
  log "bind ok verify=$HV mounts=$M label=$LZ"
  if [ "$HV" != "$EXP_P" ] || [ "$M" -lt 1 ] || [ "$LZ" != "u:object_r:vendor_file:s0" ]; then
    log "verify FAILED; unmounting"
    umount "$DST" 2>>"$LOG"
  fi
else
  log "bind FAIL"
fi
log "done"
