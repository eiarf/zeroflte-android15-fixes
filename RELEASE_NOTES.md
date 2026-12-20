# MagicOS 8 (Android 14) -- Samsung Galaxy S6 Flat (`zeroflte`) [20261220]

> [!IMPORTANT]
> **Back up everything first and read the install steps below.** This
> port needs the big SYSTEM partition layout. Flashing it on the wrong
> layout will not boot. This is a pre-release, not a final build.

> [!NOTE]
> **Provided As-Is (Pre-Release -- Tested On My Phone Only):**
> Hi! This is my first ever GSI port. I spent days on this so hopefully this is good enough,
> but idk. I built and tested this on my own Galaxy S6 Flat and it is
> running on my phone now. It is not perfect yet, please read the
> known issues first. If you run into an issue, please open an issue
> in this repository and attach a logcat if you can.

**Build Type:** `pre-release` · **SELinux:** `Permissive` ·
**Variant:** `NikGapps Core + HMS kept` · **Kernel:** `CometKernel` ·
**Source:** [magicos8-zeroflte branch](https://github.com/eiarf/zeroflte-android15-fixes/tree/magicos8-zeroflte)

## Known Issues (As-Is)
1. **Green camera preview, sometimes persistent:** after switching
   cameras or modes, the preview can turn solid green. Sometimes it
   goes away by itself in a few seconds, sometimes it stays green
   even after switching back. Toggling Photo/Video or reopening the
   camera sometimes fixes it, sometimes not. If you record while it
   is green, the video can come out green too. Photos and video do
   work on my phone, but this green thing is not fixed yet, sorry.
   I know about it, I just could not fix it in time for this
   pre-release.
2. **Camera sometimes not found:** on some boots the camera service
   loses the race at startup and the camera app says no camera is
   available. It can even come and go in the same boot. A reboot
   sometimes brings it back. I have not found the root cause yet.
3. **SIM is UNPROVEN:** my test phone has no SIM, so SIM detection,
   RIL, mobile data, calls, SMS and hotspot/tethering are NOT
   tested at all. They may work, they may not. Please do not flash
   this expecting a working phone line yet.
4. **First boot language / setup wizard:** on a clean install the
   first boot can start in Chinese and the setup wizard may not
   show up. Change the language in Settings after it boots.
5. **Not verified yet:** the EV (exposure) slider, flash, zoom and
   some camera sub-modes (like time-lapse, panorama, scan document
   and watermark). They may or may not work.
6. **SELinux is Permissive** in this build, not Enforcing. Keep that
   in mind before using it as a daily phone.
7. Only my own unit (`zeroflte`) is tested. Other S6 variants are
   not tested, flash at your own risk.

## What's Changed
- MagicOS 8.0.0.172 (Android 14) from the Honor X40 GT, ported to the
  Galaxy S6 Flat. The donor system comes from the MysticGSI build; I
  adapted it to this phone's old Exynos 7420 hardware, partition
  layout and vendor side.
- Touch, Wi-Fi, fingerprint, Bluetooth audio, speaker, microphone,
  brightness, button light and MTP file transfer work on my phone.
- NikGapps Core is included and HMS is kept, so Google apps and
  Huawei services run side by side.
- BakaSU root is included in the kernel. The BakaSU manager app is
  not in the zip, you need to install it manually yourself:
  https://github.com/Baka-SU/BakaSU/releases
- Scrolling is tuned for this old hardware and 3 GB RAM, because I
  actually want to use this phone, not just boot it once.

### Camera bring-up
The Honor camera app did not work at all at first: black preview, no
photos, and it crashed when switching cameras. I fixed it step by
step until front and rear preview, photos and 1080p video recording
with sound worked on my phone. Front video even passed a 5 minute
recording. There is a small camera shim in the vendor side that
keeps the Honor camera talking to this old Samsung hardware; it
writes some extra log lines, that is known and harmless for now.
The green preview in Known Issues is what is left.

## Install
1. Back up your data and your EFS. This will wipe your phone.
2. Make sure your phone already has the big SYSTEM partition layout
   this port needs (SYSTEM around 9.42 GB on my phone). I do not
   have a repartition guide ready yet, so please only flash this if
   you already know how to repartition this phone safely. On the
   stock layout it will not fit and will not boot.
3. Boot into TWRP.
4. Wipe: Dalvik/ART Cache, Cache, System, and Data. Format Data if
   your data is encrypted.
5. Flash the zip.
6. Wipe Cache/Dalvik once more, then reboot. The first boot takes a
   while, please be patient.
7. If the first boot starts in Chinese and no setup wizard shows
   up, change the language in Settings. If the camera preview is
   green or the camera is not found, see Known Issues above before
   reporting.

Clean-install test result for this exact zip: I flashed this exact
zip on my phone (flash verify and readback OK, 276 seconds),
formatted data and cache, and it clean-booted successfully
(`boot_completed=1`, 319 services up, about 5 minutes 42 seconds
for the first boot, 2026-12-20).

## Source

Let me explain the source properly, because "port source" alone
does not say much:

This is a GSI port, not a ROM built from full Android source.
The system is MagicOS 8.0.0.172 (Honor X40 GT, Android 14) from
the MysticGSI build, and I adapted it to my Galaxy S6 Flat
(zeroflte). The kernel is CometKernel 3.10.108 for Exynos 7420
(github.com/eiarf/Cometkernel-7420 (fork of garrett20090/Cometkernel-7420, branch magicos8-zeroflte)), with BakaSU. The vendor side is kang from UranusOS rom,
adapted by me -- permission from the UranusOS authors
is still open, I am saying that honestly here, credits are not
the same as permission. NikGapps Core is included, HMS is kept,
and the BakaSU manager app has to be installed manually.

In the [magicos8-zeroflte branch](https://github.com/eiarf/zeroflte-android15-fixes/tree/magicos8-zeroflte)
you can find:

- `project-manifest.yaml` + `zeroflte-magicos8.xml` -- manifest of
  where the pieces came from
- `CHECKPOINT.md` -- my full checkpoint/work log of the port
- `patches/` -- shim source and patch scripts I wrote, including
  the camera provider shim, the video fence fix and the
  media.codec fd-leak strip that are in this exact zip
  (see `patches/README.md` for the full list)
- `tools/` -- small repack/audit/preflight scripts

What is not in the branch: the donor system, vendor blobs, raw
base trees and raw logs, so the branch alone cannot rebuild the
exact zip. It is manifest + checkpoint + patches + tools, not a
full source tree.

## SHA-256 Checksum
- `MagicOS8-zeroflte-20261220-fixed.zip` (3,756,217,440 bytes):
  `162134d27f77516db5e0fc12560ea34824cfc6ef30f177f7bfd16b7ad61f070c`

Built with AI assistance. Credits to MysticGSI for the donor GSI,
CometKernel for the kernel, and the UranusOS vendor side I kanged
and adapted for this phone.
