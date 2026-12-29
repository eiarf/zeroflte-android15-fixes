#!/system/bin/sh
T=hisuite,mtp,mass_storage,adb,hdb
while true; do
  if [ "$(getprop sys.usb.config)" != "$T" ]; then
    setprop persist.sys.usb.config "$T"
    setprop sys.usb.config "$T"
    timeout 4 settings put global adb_enabled 1
  fi
  sleep 5
done
