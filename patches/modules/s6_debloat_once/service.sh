#!/system/bin/sh
# One-shot first-boot debloat for clean install (36 packages removed on /data before format).
# App Market (com.hihonor.appmarket) and HiSpace (com.huawei.appmarket) are KEPT so Themes & Font work.
# Self-disables after all removals are confirmed, or after 3 failed attempts.
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_debloat_once.log
ATT="$MODDIR/attempts"

log() { echo "$(date '+%m-%d %H:%M:%S') $*" >> "$LOG"; }

PKGS="com.android.dreams.basic com.android.dreams.phototable com.android.printspooler com.baidu.swan com.hihonor.airlink com.hihonor.android.airsharing com.hihonor.android.instantshare com.hihonor.assistant com.hihonor.compass com.hihonor.email com.hihonor.game.kitserver com.hihonor.gameassistant com.hihonor.hiboard com.hihonor.koBackup com.hihonor.lens com.hihonor.linktowindowsservice com.hihonor.magazine com.hihonor.magicvoice com.hihonor.notepad com.hihonor.popularapps com.hihonor.printassistant com.hihonor.printservice com.hihonor.privatespace com.hihonor.search com.hihonor.searchservice com.hihonor.smartiot com.hihonor.suggestion com.hihonor.tips com.hihonor.videoeditor com.hihonor.vmall com.hihonor.wallet com.honor.yoyoappsug com.honor.yoyocards com.huawei.music com.huawei.wallet com.microsoftsdk.crossdeviceservicebroker"

while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 2; done
sleep 10
log "start user0 debloat"

pm list packages --user 0 > /data/local/tmp/s6_debloat_before.txt 2>/dev/null
fail=0
for pkg in $PKGS; do
    if grep -q "^package:${pkg}$" /data/local/tmp/s6_debloat_before.txt; then
        out=$(pm uninstall --user 0 "$pkg" 2>&1)
        rc=$?
        if echo "$out" | grep -q '^Success'; then
            log "removed $pkg"
        elif echo "$out" | grep -q 'not installed for 0'; then
            log "already-absent $pkg"
        else
            log "FAIL $pkg rc=$rc out=$out"
            fail=$((fail+1))
        fi
    else
        log "absent $pkg"
    fi
done

pm list packages --user 0 > /data/local/tmp/s6_debloat_after.txt 2>/dev/null
still=""
for pkg in $PKGS; do
    if grep -q "^package:${pkg}$" /data/local/tmp/s6_debloat_after.txt; then
        still="$still $pkg"
    fi
done
if [ -n "$still" ]; then
    log "still installed:$still"
    fail=$((fail+1))
fi

n=0
[ -f "$ATT" ] && n=$(cat "$ATT" 2>/dev/null)
case "$n" in ''|*[!0-9]*) n=0 ;; esac
n=$((n+1))
echo "$n" > "$ATT"

if [ $fail -eq 0 ]; then
    log "OK attempt=$n; disabling module"
    touch "$MODDIR/disable"
elif [ $n -ge 3 ]; then
    log "LIMIT attempt=$n fail=$fail; disabling after 3 attempts"
    touch "$MODDIR/disable"
else
    log "RETRY attempt=$n fail=$fail"
fi
