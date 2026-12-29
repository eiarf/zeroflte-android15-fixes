#!/system/bin/sh
# S6 Fence ABI + dqbuf race fix (v1.1): bind-mount patched vendor camera libs over read-only /system/vendor/lib.
# Verifies source and destination hashes first. If any bind or verify fails, unmounts what
# this run mounted and leaves the original vendor libs active.
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_cam_fence.log
DST=/system/vendor/lib
FILES="libexynoscamera3.so libexynoscamera.so libexynoscamera_shim.so"
log() { echo "$(date '+%m-%d %H:%M:%S') post-fs-data: $*" >> "$LOG"; }
exp_p() {
  case "$1" in
    libexynoscamera3.so) echo "dc9beeb8129e9d3d2044a6cd0e1da5e7e1c643e578a03a8b76de8b7ad253ef55" ;;
    libexynoscamera.so) echo "31949b0879e907d1d91579708ac0659fce203999b9ef19988c903982d3ee8858" ;;
    libexynoscamera_shim.so) echo "394ddaa13c161aceb62135cfe74d15556a4d911785582915ec6e63095370456c" ;;
  esac
}
exp_o() {
  case "$1" in
    libexynoscamera3.so) echo "9e39f6da2f1024b58930c2f921050961e5c3f05f93a5849dc7c52058137cb421" ;;
    libexynoscamera.so) echo "39b5708c835a25b0cb04f73c0339280088c6da7b59dc3c469474f431836dd901" ;;
    libexynoscamera_shim.so) echo "f231bf49b21f5d3e22838584785f63f4624f16b9a8a51db7180f17ce7fa5e566" ;;
  esac
}
log "start"
ok=1
mounted=""
for f in $FILES; do
  src="$MODDIR/$f"; dst="$DST/$f"; ep=$(exp_p "$f"); eo=$(exp_o "$f")
  if [ ! -f "$src" ] || [ ! -f "$dst" ]; then log "missing $f"; ok=0; continue; fi
  hs=$(sha256sum "$src" | cut -d' ' -f1)
  if [ "$hs" != "$ep" ]; then log "source hash mismatch $f got=$hs"; ok=0; fi
  hd=$(sha256sum "$dst" | cut -d' ' -f1)
  if [ "$hd" != "$ep" ] && [ "$hd" != "$eo" ]; then log "unexpected dst hash $f got=$hd"; ok=0; fi
done
if [ "$ok" = "1" ]; then
  for f in $FILES; do
    src="$MODDIR/$f"; dst="$DST/$f"; ep=$(exp_p "$f")
    hd=$(sha256sum "$dst" | cut -d' ' -f1)
    if [ "$hd" = "$ep" ]; then log "already patched at dst $f"; continue; fi
    chown 0:2000 "$src" 2>>"$LOG"
    chmod 0644 "$src" 2>>"$LOG"
    chcon u:object_r:vendor_file:s0 "$src" 2>>"$LOG"
    if mount --bind "$src" "$dst" 2>>"$LOG"; then
      mounted="$mounted $f"
      log "bind $f ok"
    else
      log "bind $f FAIL"
      ok=0
    fi
  done
fi
if [ "$ok" = "1" ]; then
  for f in $FILES; do
    dst="$DST/$f"; ep=$(exp_p "$f")
    hd=$(sha256sum "$dst" | cut -d' ' -f1)
    m=$(grep -c " $dst " /proc/mounts)
    lz=$(ls -Z "$dst" 2>/dev/null | awk '{print $1}')
    log "verify $f dst=$hd mounts=$m label=$lz"
    [ "$hd" = "$ep" ] || ok=0
    [ "$m" -ge 1 ] || ok=0
    case "$lz" in u:object_r:vendor_file:s0) ;; *) ok=0 ;; esac
  done
fi
if [ "$ok" != "1" ]; then
  for f in $mounted; do
    dst="$DST/$f"
    if grep -q " $dst " /proc/mounts; then
      umount "$dst" 2>>"$LOG"
      log "rollback umount $f rc=$?"
    fi
  done
  log "RESULT=FAIL originals active"
else
  log "RESULT=PASS"
fi
