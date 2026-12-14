# Evolution X 17.0 (Android 17) — Samsung Galaxy S6 Flat (`zeroflte` / `SM-G920F` / `SM-G920I`) `[20261210]`

> [!IMPORTANT]
> **Install the Google app first:** After the first boot, install the **Google app** from the Play Store **before** opening Pixel Launcher settings. Without it, Pixel Launcher settings crash every time. This is a known issue in this build, not a broken install.

> [!NOTE]
> **Provided As-Is (Early Build — Tested On My Phone Only):**
> I built and tested this on my own Galaxy S6 Flat, and it is running on my phone now. It is an early build, so there may still be bugs I have not found or fixed yet. If you run into an issue, please open an issue in this repository and attach a logcat if you can.
>
> **Note on `boot.img`:** The attached OTA ZIP already embeds the updated `boot.img` (with fingerprint patch `0044`). The installer only flashes `SYSTEM` and `BOOT`, so it will not overwrite an already-installed TWRP.

**Build Type:** `user` · **SELinux:** `Enforcing` · **Variant:** `GAPPS` (slim pico set) · **Kernel:** `Linux 6.6.144-4k` + `SukiSU-Nova` · **Patchset:** [`0001..0044`](https://github.com/eiarf/zeroflte-android15-fixes/tree/evox-17/patches/kernel) · **Source:** [`evox-17`](https://github.com/eiarf/zeroflte-android15-fixes/tree/evox-17)

---

## Known Issues (As-Is)
1. **Pixel Launcher settings crash without the Google app:** The slim GApps set does not include the Google app (`com.google.android.googlequicksearchbox`), and Pixel Launcher settings crash on open without it. Installing the Google app from the Play Store fixes it.
2. **Recovery / TWRP safety:** The OTA ZIP (`updater-script`) only flashes `SYSTEM` and `BOOT` (`boot.img`), so it **will not overwrite an already-installed TWRP** (keep *Update recovery* disabled in Developer Options). Do not flash the ROM's standalone recovery image as it hangs at the Samsung splash logo.
3. **Not tested yet:** SIM/calls, GPS fix, Bluetooth audio, headset after deep sleep, and a clean install from a wiped phone. Only my own unit has been tested; the installer accepts `zeroflte`, `zerofltexx`, `zeroflteskt`, `zerofltetmo`, `zerofltebmc`, `zerofltelgt` and `zerofltektt`.

---

## What's Changed (Evolution X port + `0044`)

### Evolution X 17 Base (from RisingOS 9 checkpoint `261206-1255`)
- **Base:** My RisingOS 9 Android 17 device work for `zeroflte` (kernel patches `0001..0043`, hardware FIMC-IS ISP camera + `ak7375` AF, Bluetooth deep-sleep pinctrl, `vfs7xxx` fingerprint, `schedutil` + `teo` cpuidle) rebased onto Evolution X `cnb` (Android 17).
- **Platform patches:** 33 patches ported to Evolution X / AOSP 17 / LineageOS 24 (graphics and camera buffers, composer, NFC, fonts, telephony, build system).
- **GApps:** Slim pico set trimmed for 3 GB RAM and a small system partition, with Pixel Launcher kept. Blur, Dolby and ViPER removed. Face unlock enabled, quick tap disabled.
- **Verification (my phone):** Boots with SELinux `Enforcing`, no crashes in normal use, 19+ hours uptime without a reboot. Both cameras take photos, face unlock enrols, Wi-Fi connects, Bluetooth pairs, speaker and 3.5 mm jack work, hardware AVC/HEVC/VP8 codecs present.

### Fingerprint After Deep Sleep (Patch `0044`)
- **Fix:** `vfsspi_pm_resume()` now restores the fingerprint sensor LDO that `vfsspi_pm_suspend()` cut, matching stock behaviour.
- **Root Cause:** The driver powered the sensor down on suspend and never powered it back up on resume, and the HAL never re-sent `POWER_ON`, so enrolment failed after the first deep sleep (`FP Sensor is out of order`, error `8/2`).
- **Verification (my phone):** Fingerprint enrols and unlocks, including after the phone sleeps; HAL deaths `0`.

---

## SHA-256 Checksum
- `EvolutionX-17.0-20261210-zeroflte-12.5-Unofficial.zip`: `e912d8382df3b30db6d4d99611011b06c3deaa4bfe4a89265e2519cb6eee9927`

---

Built with AI assistance. Credits to Evolution X, LineageOS, crDroid, and everyone whose device trees and patches made Android 17 possible on this phone.
