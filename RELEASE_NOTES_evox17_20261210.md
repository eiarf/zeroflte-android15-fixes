Evolution X 17.0 (Android 17) for the Samsung Galaxy S6 Flat (`zeroflte`), built on a mainline 6.6 kernel.

**IMPORTANT: after the first boot, install the Google app from the Play Store before opening Pixel Launcher settings. Without the Google app, Pixel Launcher settings crash every time. This is a known issue in this build, not a broken install.**

## Read this first

I built and tested this on my own Galaxy S6 Flat, and it is running on my phone now. It is an early, unofficial build, so there may still be bugs I have not found or fixed yet. If you run into an issue, please open an issue in this repository and attach a logcat if you can. That helps me a lot.

A few things to know before flashing:

- Back up everything first, and keep a way back to your previous ROM.
- Do not flash the `recovery.img` inside this zip. It does not boot. Keep your existing TWRP. The installer only writes SYSTEM and BOOT.
- Install the Google app from the Play Store before opening Pixel Launcher settings (see above).
- SIM/calls, GPS fix, Bluetooth audio and a clean install from a wiped phone are not tested yet.

## What works on my phone

- Boots, SELinux Enforcing, no crashes in normal use, 19+ hours uptime without a reboot.
- Display and touch, 1440x2560 @ 60 Hz, Panfrost GPU.
- Both cameras (rear and front) take photos; face unlock enrols.
- Fingerprint enrols and unlocks, including after the phone sleeps.
- Wi-Fi connects, Bluetooth turns on and pairs.
- Speaker and 3.5 mm jack, hardware video codecs (AVC/HEVC/VP8).
- SukiSU-Nova root is in the kernel; install the manager app separately.
- Pixel Launcher, face unlock, Play Store and Play services included (slim "pico" GApps set).

## What I changed to make this build

Base: my RisingOS 9 Android 17 device work for `zeroflte`, rebased onto Evolution X `cnb` (Android 17).

- **Kernel:** mainline 6.6.144 with 44 patches: display, audio codec and jack, camera ISP, GPU (Panfrost), Wi-Fi, Bluetooth sleep, sensors, GNSS, thermal/ASV tuning, deep-sleep power fixes, SukiSU-Nova.
- **Fingerprint fix:** the sensor driver cut power to the fingerprint sensor when the phone slept and never restored it, so enrolment failed after the first deep sleep. It now restores power on resume, matching stock behaviour.
- **Platform patches:** 33 patches ported to Evolution X / AOSP 17 / LineageOS 24 (graphics, camera buffers, composer, NFC, fonts, telephony, build system).
- **GApps:** slim pico set, trimmed for 3 GB RAM and a small system partition. Pixel Launcher kept. Blur, Dolby and ViPER removed.
- **Face unlock** enabled. Quick tap disabled.
- Built for the standard `zeroflte` partition size. The installer accepts `zeroflte`, `zerofltexx`, `zeroflteskt`, `zerofltetmo`, `zerofltebmc`, `zerofltelgt` and `zerofltektt`, but I have only tested my own unit.

## Install

1. Back up everything.
2. Boot your existing TWRP. Do not flash the recovery image from this zip.
3. Install the zip. It writes SYSTEM and BOOT only; your data is kept on a dirty flash.
4. First boot takes a few minutes.
5. Install the Google app from the Play Store before opening Pixel Launcher settings.

## Files

- `EvolutionX-17.0-20261210-zeroflte-12.5-Unofficial.zip` — the ROM.
- `SHA256SUMS.txt` — checksum. Please verify before flashing.

Source, patches, build scripts and my project checkpoint are in this repository on the `evox-17` branch.

## Credits

Evolution X, LineageOS, crDroid, and everyone whose device trees and patches made Android 17 possible on a 2015 phone. I built this with AI assistance.
