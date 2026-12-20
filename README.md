# MagicOS 8 zeroflte source

Hi, this branch is the source side of my MagicOS 8 pre-release for
the Galaxy S6 Flat (zeroflte). Please read this first so you know
what this actually is:

This is a GSI port, not a ROM built from full Android source. The
system is MagicOS 8.0.0.172 (Honor X40 GT, Android 14) from the
MysticGSI build, adapted by me to this old Exynos 7420 phone. The
kernel is CometKernel 3.10.108 for Exynos 7420
(github.com/eiarf/Cometkernel-7420 (fork of garrett20090/Cometkernel-7420, branch magicos8-zeroflte)). The vendor side is kang from UranusOS rom,
adapted by me -- permission from the UranusOS authors is still open, I am
writing that here honestly, credits alone are not permission.
NikGapps Core is included and HMS is kept. BakaSU root is in the
kernel, but the BakaSU manager app is not in the zip, install it
manually yourself.

What is in this branch:

- `project-manifest.yaml` and `zeroflte-magicos8.xml` -- the manifest
  of where the pieces came from.
- `CHECKPOINT.md` -- my full work log/checkpoint of the port.
- `RELEASE_NOTES.md` -- the pre-release notes, including known
  issues (green camera, SIM/RIL/data/call/SMS/tether unproven,
  and more).
- `patches/` -- shim source and patch scripts I wrote during
  bring-up. See `patches/README.md` for which ones are verified
  final in the released zip and which are supporting scripts.
- `tools/` -- small repack/audit/preflight scripts used for the port.

What is NOT here: the donor system, vendor blobs, raw base
device/kernel/vendor trees, raw logs, and diagnostic/probe code.
So this branch alone cannot rebuild the exact zip -- it is the
manifest, checkpoint, patches and tools, not a full source tree.
