#!/system/bin/sh
# One-shot first-boot Google removal (clean install: ROM system.img still carries GMS/GSF/Phonesky).
# Removes all Google/NikGApps packages for user 0 (reversible with restore.sh / install-existing).
# Does NOT touch accounts DB, fingerprint XML, camera, touch, or non-Google packages.
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_google_off.log
ATT="$MODDIR/attempts"
PKGS="com.android.vending com.google.android.gms com.google.android.gsf com.google.android.syncadapters.calendar com.google.android.syncadapters.contacts com.nikgapps.overlay.gmscore"

log() { echo "$(date '+%m-%d %H:%M:%S') $*" >> "$LOG"; }

[ -f "$MODDIR/disable" ] && exit 0
while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 1; done
sleep 2
log "start user0 google-off"

EXTRA=$(pm list packages -u 2>/dev/null | grep -E '^package:(com\.google\.|com\.android\.vending|com\.nikgapps)' | sed 's/^package://')
LIST=$(echo "$PKGS $EXTRA" | tr ' ' '\n' | grep -v '^$' | sort -u)

fail=0
for pkg in $LIST; do
    if pm list packages --user 0 2>/dev/null | grep -q "^package:${pkg}$"; then
        am force-stop "$pkg" 2>/dev/null
        out=$(pm uninstall --user 0 "$pkg" 2>&1)
        rc=$?
        if echo "$out" | grep -q '^Success'; then
            log "removed $pkg"
        elif echo "$out" | grep -q 'not installed for 0'; then
            log "already-absent $pkg"
        else
            out2=$(pm disable-user --user 0 "$pkg" 2>&1)
            rc2=$?
            if pm list packages --user 0 2>/dev/null | grep -q "^package:${pkg}$"; then
                log "FAIL $pkg rc=$rc out=$out disable_out=$out2 disable_rc=$rc2"
                fail=$((fail+1))
            else
                log "disabled $pkg out=$out2"
            fi
        fi
    else
        log "absent $pkg"
    fi
done

still=$(pm list packages --user 0 2>/dev/null | grep -E '^package:(com\.google\.|com\.android\.vending|com\.nikgapps)' | sed 's/^package://' | tr '\n' ' ')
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
