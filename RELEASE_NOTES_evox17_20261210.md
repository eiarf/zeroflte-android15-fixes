Evolution X 17.0 (Android 17) for the Samsung Galaxy S6 Flat (`zeroflte`), built on a mainline 6.6 kernel.

**IMPORTANT: after the first boot, install the Google app from the Play Store before opening Pixel Launcher settings. Without the Google app, Pixel Launcher settings crash every time. This is a known issue in this build, not a broken install.**

**This is an early, unofficial build. It was produced with heavy AI assistance and has only been tested on one phone. Flash at your own risk, keep a full backup, and do not use it as your only phone until you have tested it yourself.**

## Read this first

- **This exact zip has not been flashed yet.** It is the same system image as the build that ran on the maintainer's phone for days, plus a fingerprint fix in the boot image. The newer build with the full Google app baked in is **not** published, because it was built for one specific unit's partition size and may not install on other S6 units.
- **Pixel Launcher settings will crash until you install the Google app** from the Play Store. The slim GApps set in this build does not include it. Installing the Google app fixes it.
- **Known kernel panic:** the phone can reboot by itself with a `synchroomus_external_abort` panic, a long-standing issue in this kernel lineage, usually when switching audio apps. It happened once on the maintainer's phone the day before this release. This build does not fix it.
- **Idle drain is higher than it should be.** Measured on the maintainer's phone: about 1.7%/hour with the screen off, and roughly 1 in 6 deep-sleep attempts fails. Cause not yet proven.
- **Untested:** SIM/calls, GPS fix, Bluetooth audio, headset after deep sleep, NFC, IR, clean install from a wiped phone.
- Do **not** flash the `recovery.img` inside this zip. It does not boot. Keep your existing TWRP. The installer only writes SYSTEM and BOOT.

## What works (tested on the maintainer's Galaxy S6 Flat)

- Boots, SELinux **Enforcing**, no crashes in normal use, 19+ hours uptime without a reboot.
- Display and touch, 1440x2560 @ 60 Hz, Panfrost GPU.
- Both cameras (rear and front) take photos; face unlock enrols.
- Fingerprint enrols and unlocks, including after the phone sleeps.
- Wi-Fi connects, Bluetooth turns on and pairs.
- Speaker and 3.5 mm jack, hardware video codecs (AVC/HEVC/VP8).
- SukiSU-Nova root is in the kernel; install the manager app separately.
- Pixel Launcher, face unlock, Play Store and Play services included (slim "pico" GApps set).

## What was changed to make this build

Base: the maintainer's RisingOS 9 Android 17 device work for `zeroflte` (kernel patches 0001-0043), rebased onto Evolution X `cnb` (Android 17).

- **Kernel:** mainline 6.6.144 with 44 patches: display, audio codec and jack, camera ISP, GPU (Panfrost), Wi-Fi, Bluetooth sleep, sensors, GNSS, thermal/ASV tuning, deep-sleep power fixes, SukiSU-Nova.
- **Fingerprint fix (kernel patch 0044):** the sensor driver cut power to the fingerprint sensor when the phone slept and never restored it, so enrolment failed after the first deep sleep. The driver now restores power on resume, matching stock behaviour.
- **Platform patches:** 33 patches ported to Evolution X / AOSP 17 / LineageOS 24 (graphics, camera buffers, composer, NFC, fonts, telephony, build system).
- **GApps:** slim pico set, trimmed for 3 GB RAM and a small system partition. Pixel Launcher kept. Blur, Dolby and ViPER removed.
- **Face unlock** enabled. Quick tap disabled.
- System image is built for the standard `zeroflte` partition size, so it should install on any Galaxy S6 Flat variant listed in the installer check (`zeroflte`, `zerofltexx`, `zeroflteskt`, `zerofltetmo`, `zerofltebmc`, `zerofltelgt`, `zerofltektt`). Only the maintainer's unit has been tested.

## Install

1. Back up everything. This build is early.
2. Boot your existing TWRP. Do not flash the recovery image from this zip.
3. Install the zip. It writes SYSTEM and BOOT only; your data is kept on a dirty flash. A clean install has not been tested.
4. First boot takes a few minutes.
5. Install the Google app from the Play Store before opening Pixel Launcher settings.

## Files

- `EvolutionX-17.0-20261210-zeroflte-12.5-Unofficial.zip` — the ROM.
- `SHA256SUMS.txt` — checksum. Verify before flashing.

Source, patches, build scripts and the project checkpoint are in this repository on the `evox-17` branch, so the build can be reproduced and continued later.

## Credits

Evolution X, LineageOS, crDroid, the mainline Exynos 7420 work this builds on, and everyone whose device trees and patches made Android 17 possible on a 2015 phone. Built with AI assistance; mistakes are ours, please report them with logs.
