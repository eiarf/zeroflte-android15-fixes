#!/system/bin/sh
# MagicOS8 S6 brightdisp3: panel stuck6/setting255 + bar hitam/punchhole/
# offset kiri + lampu tombol permanen + nav physical-only.
# Android-side, reversible, NO reboot. Executor only.
# Usage: adb shell sh /data/local/tmp/brightdisp3_android.sh <mode>
#   diag        read-only: penentu semua hipotesis + screencap
#   test-sweep  manual 30/124/255, panel tiap langkah, restore.
#               panel~52/213/439=skala439 sehat; ~30/124/255=raw sehat;
#               ~1/5/11=mismatch skala10000 Honor; tetap6=HAL/framework kunci
#   fix-all     brightness manual124+adj0+extra-dim off, cutout emulation
#               off+noCutout on, wm reset, nav physical (gesture0 +
#               immersive.navigation + NavBarHide overlay bila ada),
#               button_key_light=-1 + tulis node touchkey bila writable
#   rollback    dari /data/local/tmp/brightdisp3_before.txt (tidak ditimpa)
MODE="${1:-diag}"
BEFORE=/data/local/tmp/brightdisp3_before.txt
PANEL=/sys/class/backlight/panel
TK=/sys/class/sec/sec_touchkey/brightness
panel_val() { cat "$PANEL/brightness" 2>/dev/null; }
getv() { settings get "$1" "$2" 2>/dev/null; }

diag() {
  echo "== boot/id =="; id; getprop sys.boot_completed; getprop qemu.hw.mainkeys
  echo "== brightness: setting255+panel6 penentu mode/target =="
  echo "brightness=$(getv system screen_brightness) mode=$(getv system screen_brightness_mode) adj=$(getv system screen_auto_brightness_adj)"
  echo "extra_dim=$(getv secure reduce_bright_colors_activated) strength=$(getv secure reduce_bright_colors_level) battery_saver=$(getv global low_power)"
  settings list system 2>/dev/null | grep -iE 'bright|button_key'
  for d in /sys/class/backlight/*; do
    [ -d "$d" ] && echo "$d brightness=$(cat $d/brightness 2>/dev/null) actual=$(cat $d/actual_brightness 2>/dev/null) max=$(cat $d/max_brightness 2>/dev/null) bl_power=$(cat $d/bl_power 2>/dev/null)"
  done
  ls -lZ "$PANEL/brightness" 2>&1
  dumpsys display 2>/dev/null | grep -iE 'mAmbientLightSensor|mBrightness|BrightnessFloat|cutout|mBaseDisplayInfo' | head -n 30
  dumpsys power 2>/dev/null | grep -iE 'brightness|mWakefulness|mScreenBrightness' | head -n 20
  echo "HwNormalized_null=$(logcat -d 2>/dev/null | grep -c 'HwNormalizedBrightnessMapping: mData is null')"
  logcat -d 2>/dev/null | grep -E 'Animating brightness|BrightnessEvent|hbm_dimming|HwNotchUtils' | tail -n 8
  echo "== display/bar hitam/offset: mask shrink = mDisplayRect < base =="
  wm size; wm density; wm overscan 2>&1 | head -n 2
  echo "display_density_forced=$(getv secure display_density_forced) font_scale=$(getv system font_scale)"
  dumpsys window displays 2>/dev/null | grep -iE 'Display:|mDisplayRect|mBaseDisplayRect|mOverrideDisplayRect|cutout|density|mNavigationBar' | head -n 30
  echo "== overlay cutout+navbar ([x]=enabled) =="
  cmd overlay list 2>/dev/null | grep -iE 'cutout|navbar|navigation'
  pm list packages 2>/dev/null | grep -iE 'cutout|navbar|navigation'
  echo "== nav physical-only state =="
  echo "secure_gesture_navigation=$(getv secure secure_gesture_navigation) navigation_mode=$(getv secure navigation_mode) policy_control=$(getv global policy_control)"
  dumpsys window windows 2>/dev/null | grep -iE 'NavigationBar|GestureNav' | head -n 10
  echo "== lampu tombol =="
  echo "button_key_light=$(getv system button_key_light) node=$TK val=$(cat $TK 2>/dev/null)"
  ls -lZ /sys/class/sec/sec_touchkey/ 2>&1 | head -n 15
  ls -lZ /sys/class/leds/ 2>/dev/null | grep -iE 'button|touchkey'
  service check android.hardware.light.ILights/default 2>&1
  dumpsys lights 2>/dev/null | head -n 30
  echo "== input fisik =="
  dumpsys input 2>/dev/null | grep -iE 'sec_touchkey|Gesture Monitor' | head -n 10
  ls -l /system/usr/keylayout/sec_touchkey.kl 2>&1; cat /system/usr/keylayout/sec_touchkey.kl 2>/dev/null
  screencap -p /data/local/tmp/brightdisp3_diag.png 2>/dev/null \
    && ls -l /data/local/tmp/brightdisp3_diag.png \
    && echo "screencap penuh+foto crop/bar=mask/HWC; screencap ikut bar/crop=WMS/cutout"
  echo DIAG_OK
}

save_before() {
  if [ -f "$BEFORE" ]; then echo "before ada, tidak ditimpa"; cat "$BEFORE"; return; fi
  {
    for kv in "system screen_brightness" "system screen_brightness_mode" \
      "system screen_auto_brightness_adj" "system button_key_light" \
      "secure reduce_bright_colors_activated" "secure display_density_forced" \
      "secure secure_gesture_navigation" "secure navigation_mode" \
      "global policy_control"; do
      set -- $kv; echo "$1.$2=$(getv $1 $2)"
    done
    echo "wm_size=$(wm size 2>/dev/null | tr '\n' ';')"
    echo "wm_density=$(wm density 2>/dev/null | tr '\n' ';')"
    echo "panel=$(panel_val) touchkey=$(cat $TK 2>/dev/null)"
    cmd overlay list 2>/dev/null | grep -iE 'cutout|navbar|navigation' \
      | while read -r line; do echo "overlay:$line"; done
  } > "$BEFORE" 2>&1
  echo "before saved $BEFORE"; cat "$BEFORE"
}

case "$MODE" in
  diag) diag ;;
  test-sweep)
    save_before
    OB=$(getv system screen_brightness); OM=$(getv system screen_brightness_mode)
    settings put system screen_brightness_mode 0
    settings put system screen_auto_brightness_adj 0.0
    settings put secure reduce_bright_colors_activated 0
    for v in 30 124 255; do
      settings put system screen_brightness $v; sleep 3
      echo "SWEEP set=$v readback=$(getv system screen_brightness) panel=$(panel_val)/$(cat $PANEL/max_brightness 2>/dev/null)"
    done
    logcat -d 2>/dev/null | grep -E 'Animating brightness|hbm_dimming' | tail -n 4
    settings put system screen_brightness "$OB"
    settings put system screen_brightness_mode "$OM"
    sleep 2; echo "restored brightness=$OB mode=$OM panel=$(panel_val)"
    echo "VERDICT baca slope: 52/213/439 sehat439; 30/124/255 raw; 1/5/11 skala10000; 6/6/6 kunci HAL"
    echo TEST_SWEEP_OK ;;
  fix-all)
    save_before
    # 1 display/offset: lepas override persisten (s6_display tidak re-apply)
    wm overscan reset 2>&1; wm size reset; wm density reset
    settings delete secure display_density_forced
    # 2 cutout/bar hitam/punchhole: matikan emulation, nyalakan noCutout
    cmd overlay list 2>/dev/null | grep -i 'cutout.emulation' | grep '^\[x\]' \
      | sed 's/^\[x\] //' | while read -r pkg; do
          case "$pkg" in *noCutout*) echo "keep $pkg" ;;
            *) echo "disable $pkg"; cmd overlay disable "$pkg" ;; esac
        done
    if cmd overlay list 2>/dev/null | grep -qi 'noCutoutGSI'; then
      cmd overlay enable com.android.internal.display.cutout.emulation.noCutoutGSI
      echo "noCutoutGSI enabled"
    else echo "WARN noCutoutGSI absen: bar/mask donor perlu RRO Tier3"; fi
    # 3 brightness: manual (auto lux0+adj-0.999 = lantai min), extra-dim off
    settings put system screen_brightness_mode 0
    settings put system screen_auto_brightness_adj 0.0
    settings put secure reduce_bright_colors_activated 0
    settings put system screen_brightness 124
    # 4 nav physical-only: gesture off + immersive navbar + hide overlay
    settings put secure secure_gesture_navigation 0
    settings put secure secure_gesture_navigation_horizontalswitch 0
    settings put global policy_control immersive.navigation=*
    cmd overlay list 2>/dev/null | grep -iE 'navbar.*hide|hide.*navbar' \
      | sed 's/^\[[x ]\] //' | while read -r pkg; do
          echo "enable navbar-hide overlay $pkg"; cmd overlay enable "$pkg"
        done
    # 5 lampu tombol permanen (screen-on): -1=always-on Samsung; node langsung
    settings put system button_key_light -1
    if [ -w "$TK" ]; then echo 1 > "$TK" && echo "touchkey node=1 readback=$(cat $TK)"
    else echo "WARN touchkey node tidak writable shell: permanen via rc TWRP"; fi
    sleep 3
    echo "after brightness=$(getv system screen_brightness) mode=$(getv system screen_brightness_mode) panel=$(panel_val) touchkey=$(cat $TK 2>/dev/null)"
    wm size; wm density
    cmd overlay list 2>/dev/null | grep -iE 'cutout|navbar'
    dumpsys window windows 2>/dev/null | grep -ci NavigationBar
    screencap -p /data/local/tmp/brightdisp3_fixall.png 2>/dev/null \
      && ls -l /data/local/tmp/brightdisp3_fixall.png
    echo "QC fisik wajib: foto bar/punchhole/crop, lampu tombol, back/recents/home fisik, navbar absen"
    echo FIX_ALL_OK ;;
  rollback)
    [ -f "$BEFORE" ] || { echo ROLLBACK_FAIL_no_before; exit 1; }
    cat "$BEFORE"
    getb() { grep "^$1=" "$BEFORE" | head -n1 | cut -d= -f2-; }
    for kv in "system screen_brightness" "system screen_brightness_mode" \
      "system screen_auto_brightness_adj" "system button_key_light" \
      "secure reduce_bright_colors_activated" "secure display_density_forced" \
      "secure secure_gesture_navigation" "secure navigation_mode" \
      "global policy_control"; do
      set -- $kv; V=$(getb "$1.$2")
      if [ -n "$V" ] && [ "$V" != "null" ]; then settings put "$1" "$2" "$V"
      else settings delete "$1" "$2"; fi
    done
    wm size reset; wm density reset
    grep '^overlay:' "$BEFORE" | sed 's/^overlay://' | while read -r line; do
      case "$line" in
        '[x] '*) cmd overlay enable "${line#\[x\] }" ;;
        '[ ] '*) cmd overlay disable "${line#\[ \] }" ;;
      esac
    done
    echo "rollback brightness=$(getv system screen_brightness) mode=$(getv system screen_brightness_mode) panel=$(panel_val)"
    echo "CATATAN wm override lama di before, set manual bila memang ada"
    echo ROLLBACK_OK ;;
  *) echo "usage: $0 diag|test-sweep|fix-all|rollback"; exit 2 ;;
esac
