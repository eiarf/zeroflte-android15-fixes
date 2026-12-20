#!/bin/bash
# Offline BT host V3 32-bit build prep, 2026-12-18. No install, no phone.
# Toolchain: NDK r27d armv7a-linux-androideabi31, libc++ __1 headers
# (logs/stub_official/libcxx_v1), donor system/lib 32-bit for linking
# (audit/extracted/system/lib), link-stubs with correct SONAME built from
# frozen generated sources for vendor-only libs absent from donor system/lib
# (audio.common-V1-ndk, bluetooth.audio@2.0/@2.1). Stubs are NOT staged.
set -eu
cd "$(dirname "$0")"
ROOT=$PWD
MAGI=$ROOT/../..
SO=$MAGI/logs/stub_official
HI=$SO/platform_hardware_interfaces
NDK=$MAGI/logs/android-ndk-r27d/toolchains/llvm/prebuilt/linux-x86_64/bin
CXX=$NDK/armv7a-linux-androideabi31-clang++
DONOR=$MAGI/audit/extracted/system/lib
OUT=$ROOT/out
STUB=$ROOT/link_stubs
mkdir -p "$OUT" "$STUB"

INC="
-I$ROOT/local_override
-I$ROOT/generated_v3ndk/include
-I$ROOT/generated_imports/include
-I$ROOT/generated_hidl/include
-I$ROOT/generated_xsdc
-I$HI/bluetooth/audio/utils/aidl_session
-I$HI/bluetooth/audio/utils/session
-I$HI/bluetooth/audio/aidl/default
-I$SO/platform_system_libbase/include
-I$SO/platform_system_core/libcutils/include
-I$SO/platform_system_core/libutils/include
-I$SO/platform_system_core/libsystem/include
-I$SO/platform_system_logging/liblog/include
-I$SO/platform_system_libhidl/transport/include
-I$SO/platform_system_libhidl/base/include
-I$SO/platform_system_libhwbinder/include
-I$SO/platform_system_libfmq/include
-I$SO/platform_system_libfmq/base
-I$SO/platform_frameworks_native/libs/binder/include
-I$SO/platform_frameworks_native/libs/binder/ndk/include_ndk
-I$SO/platform_frameworks_native/libs/binder/ndk/include_platform
-I$SO/platform_frameworks_native/libs/nativebase/include
-I$ROOT/platform_hardware_libhardware_include
-I$ROOT/platform_system_media_audio/include
-I$ROOT/platform_system_media_audio_utils/include
-I$ROOT/platform_external_libxml2_include
"
CXXFLAGS="-O2 -fPIC -std=gnu++17 -fno-rtti -fno-exceptions -nostdinc++ -I$SO/libcxx_v1 -Wall -Wno-unused-parameter -Wno-unused-variable $INC"
LDFLAGS="-nostdlib++ -L$STUB -L$OUT -L$DONOR -Wl,--no-undefined -Wl,--as-needed"
# donor libc++ (__1 ABI) by explicit path so DT_NEEDED=libc++.so
LIBCXX=$DONOR/libc++.so

build_shared() { # name soname srcs... -- libs...
  local name=$1 soname=$2; shift 2
  local srcs=() libs=() seen_dd=0
  for a in "$@"; do
    if [ "$a" = "--" ]; then seen_dd=1; continue; fi
    if [ $seen_dd = 0 ]; then srcs+=("$a"); else libs+=("$a"); fi
  done
  echo "== $name"
  # shellcheck disable=SC2086
  $CXX $CXXFLAGS -shared -Wl,-soname,$soname -o "$name" "${srcs[@]}" "$ROOT/verbose_abort_shim.cpp" $LDFLAGS "${libs[@]}" "$LIBCXX" -lc -lm -ldl
}
echo "== host v5"
$CXX $CXXFLAGS -fPIE -pie -o "$OUT/android.hardware.audio.service" \
  "$ROOT/host/service.cpp" "$ROOT/verbose_abort_shim.cpp" $LDFLAGS \
  -lcutils -lbinder -lbinder_ndk -lhidlbase -llog -lutils -lhardware \
  "$LIBCXX" -lc -lm -ldl
sha256sum "$OUT/android.hardware.audio.service"
