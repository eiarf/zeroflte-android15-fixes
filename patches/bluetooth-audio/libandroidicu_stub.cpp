// Minimal libandroidicu stub for vendor namespace: donor /system/lib/libxml2.so
// needs only these two ICU callback symbols (nm -D verified 2026-12-18).
// STOP semantics: report invalid char via UErrorCode out-param (offset 6th/7th arg
// is UErrorCode* in both ICU callback signatures; keep ABI simple, no deref of
// opaque args beyond error pointer passed as last argument).
extern "C" {
__attribute__((visibility("default"))) void UCNV_FROM_U_CALLBACK_STOP_android(
    const void*, void*, const unsigned short*, int, int, int, int* err) {
  if (err) *err = 10;  // U_INVALID_CHAR_FOUND
}
__attribute__((visibility("default"))) void UCNV_TO_U_CALLBACK_STOP_android(
    const void*, void*, const char*, int, int, int* err) {
  if (err) *err = 10;  // U_INVALID_CHAR_FOUND
}
}
