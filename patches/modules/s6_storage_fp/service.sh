#!/system/bin/sh
MODDIR=${0%/*}
[ -f "$MODDIR/mount_storage.sh" ] && sh "$MODDIR/mount_storage.sh"
