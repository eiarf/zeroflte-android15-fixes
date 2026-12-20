# Patches and shim source

This is not a full Android source tree and this ROM was not built from
source like LineageOS. It is a GSI port: I took the MagicOS 8.0.0.172
(Honor X40 GT, Android 14) system from the MysticGSI build and adapted
it to my Galaxy S6 Flat (zeroflte), with CometKernel 3.10.108 for Exynos 7420
(github.com/garrett20090/Cometkernel-7420) and a vendor side
kang from UranusOS rom, adapted by me. NikGapps Core is included, HMS is
kept, and the BakaSU manager app has to be installed manually.

What is in this folder is the shim source and patch scripts I wrote
during bring-up. It is not everything: the donor system, vendor blobs
and the big base trees are not here, so you cannot rebuild the exact
zip from this branch alone. The manifest and the full checkpoint of
what was done are in the branch root.

## Verified final shims in the released zip

These three were checked by hash against the exact zip in the
pre-release (sha256 162134d27f77516db5e0fc12560ea34824cfc6ef30f177f7bfd16b7ad61f070c):

- `camera-provider-shim/libhonor_camera_tags.c` -- Honor camera tag
  shim (v16c hardened, errno). Built .so sha256 starts `f338733c`.
  Keeps the Honor camera app talking to the old Samsung camera HAL;
  it writes some extra log lines, that is a known issue.
- `camera-video-fence-fix5/libgbs_fence_fix5.c` -- video fence fix
  (fix5) that made camera video recording work. Built .so sha256
  starts `d16492d0`.
- `media-codec-fencetime-strip/libgbs_bqfix.c` -- FenceTime strip that
  stopped the media.codec fd leak during long video recording.
  Built .so sha256 starts `b4909a4f`. Includes its init rc
  `zz_s6_omx_bqfix.rc`.

Each of those folders also has the small stub headers used to build
it and the offline sim script used to check it before installing.

## Supporting patch scripts from bring-up

These were used on the way to the final image. The final state of
these fixes is inside the released system image; treat the scripts
as the record of how they were made, not as a one-click rebuild:

- `button-light/` -- button LED wrapper source and its init rc.
- `bluetooth-audio/` -- libandroidicu stub and FMQ check shim used
  for the Bluetooth A2DP audio host side, with build scripts.
- `brightness-buttonlight/` -- brightness/button-light scripts and
  the lights jar patch script.
- `codec/` -- codec fix install/rollback scripts.
- `framework/` -- services jar patch scripts (gesture, PMS).

## Not included, on purpose

- Provider strip candidates `1447c321` and `79242359` and the
  inode-guard candidate `f525ab74`: tested, inconclusive/failed,
  forbidden -- they are NOT in the released ROM, so their source is
  not published here as if it were final.
- Diagnostic apps and probes (DiagCam, ImageReader builders, GBS
  probe), raw logs, donor/vendor blobs, patched jars/.so binaries,
  and the raw base device/kernel/vendor trees.
- Vendor permission: the vendor side is kanged/adapted from
  UranusOS and permission from its authors is still open. Credits
  are in the release notes; that is not the same as permission.
