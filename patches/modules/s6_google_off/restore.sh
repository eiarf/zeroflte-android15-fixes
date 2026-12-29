#!/system/bin/sh
# Manual rollback for s6_google_off: reinstall system Google packages for user 0.
# System base APKs live in the untouched /system image; updated GMS/Play APKs are in
# fix-20261229-google-remove/backup/google_apk_backup_20261229.tar (APKs only, no credentials).
# Google account data/tokens were never backed up (by policy) and must be re-added manually.
# Keeps this module disabled so the next boot does not remove Google again.
LOG=/data/local/tmp/s6_google_off.log
PKGS="com.google.android.gms com.android.vending com.google.android.gsf com.google.android.syncadapters.contacts com.google.android.syncadapters.calendar com.nikgapps.overlay.gmscore"

log() { echo "$(date '+%m-%d %H:%M:%S') $*" >> "$LOG"; }

touch /data/adb/modules/s6_google_off/disable 2>/dev/null
log "restore start"
for pkg in $PKGS; do
    out=$(cmd package install-existing --user 0 "$pkg" 2>&1)
    rc=$?
    log "install-existing $pkg rc=$rc out=$out"
    if pm list packages --user 0 2>/dev/null | grep -q "^package:${pkg}$"; then
        pm enable --user 0 "$pkg" >/dev/null 2>&1
    fi
done
pm list packages --user 0 2>/dev/null | grep -E 'google|vending|nikgapps' >> "$LOG"
log "restore done; re-add Google account manually if needed"
