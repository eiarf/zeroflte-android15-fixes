#!/system/bin/sh
# Mount emulated storage via sdcardfs.
# vold prepareUserStorage ACL fails on kernel 3.10 ext4 without POSIX_ACL.
# Self-contained inside this module so it survives format data (no /data/local/tmp dependency).
LOG=/data/local/tmp/s6_storage_fp.log
log() { echo "$(date '+%m-%d %H:%M:%S') $*" >> "$LOG"; }

if grep -q ' /storage/emulated/0 ' /proc/self/mountinfo 2>/dev/null; then
    log "storage already mounted"
else
    i=0
    while [ $i -lt 60 ]; do
        if [ -d /data/media/0 ]; then
            mount -t sdcardfs /data/media/0 /storage/emulated/0 2>>"$LOG" && break
        fi
        i=$((i+1))
        sleep 1
    done
    if grep -q ' /storage/emulated/0 ' /proc/self/mountinfo 2>/dev/null; then
        log "storage mounted after ${i}s"
    else
        log "storage mount FAILED after ${i}s"
    fi
fi

# Persist spoofed certified fingerprint for GMS/checkin (HONOR Magic6 Pro BVL-N49, Android 14).
if [ -x /data/adb/ksu/bin/resetprop ]; then
    RP=/data/adb/ksu/bin/resetprop
    FP="HONOR/BVL-N49/HNBVL:14/HONORBVL-N49/8.0.0.200C185E2R2P2:user/release-keys"
    $RP ro.build.fingerprint "$FP"
    $RP ro.honor.build.fingerprint "$FP"
    log "fingerprint props set (BVL-N49 spoof)"
fi