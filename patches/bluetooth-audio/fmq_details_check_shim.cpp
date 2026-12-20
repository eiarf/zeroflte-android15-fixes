// Shim android::hardware::details::check(bool, const char*) untuk
// impl + session_aidl BT host V3, 2026-12-18 (rekomendasi B
// audit/AGENT_BT_SIM_20261218.md).
//
// Alasan: header FMQ (MQDescriptorBase.h alignToWordBoundary dll)
// memanggil overload (bool, const char*). Vendor /vendor/lib/libfmq.so
// (6b1bad0e..., pull device) hanya ekspor check(bool) + logError +
// errorWriteLog; overload (bool, const char*) hanya ada di
// libfmq-v33.so (di luar closure DT_NEEDED impl/session_aidl, scope
// RTLD_LOCAL tak menjamin resolusi) dan system libfmq (ter-shadow
// vendor). Tanpa definisi lokal, dlopen impl/session_aidl berisiko
// gagal "cannot locate symbol _ZN7android8hardware7details5checkEbPKc".
//
// Semantik sama libfmq FmqInternal.cpp: CHECK(exp) << message,
// yaitu diam bila true, log fatal + abort bila false. Bedanya hanya
// format log (tanpa file:line CHECK android-base; message tetap
// dicetak apa adanya, nullptr diganti "(null)" agar tidak crash di
// jalur log). Definisi yang sama dimasukkan ke impl DAN
// session_aidl (preseden verbose_abort_shim.cpp di semua artefak);
// interposisi antar keduanya / dari libfmq-v33 yang sudah termuat di
// host tidak berbahaya karena semantiknya identik.
//
// __android_log_print: liblog. impl sudah DT_NEEDED liblog;
// session_aidl kini ikut DT_NEEDED liblog (sudah ada -llog di link
// list build_v3.sh, sebelumnya gugur oleh --as-needed).
#include <cstdlib>

extern "C" int __android_log_print(int prio, const char* tag,
                                   const char* fmt, ...);

namespace android {
namespace hardware {
namespace details {

void check(bool exp, const char* message) {
  if (!exp) {
    // ANDROID_LOG_FATAL = 7, tag sama dengan libfmq ("FMQ").
    __android_log_print(7, "FMQ", "Check failed: %s",
                        message != nullptr ? message : "(null)");
    std::abort();
  }
}

}  // namespace details
}  // namespace hardware
}  // namespace android
