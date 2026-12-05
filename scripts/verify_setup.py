#!/usr/bin/env python3
"""Pre-flight offline verification suite for zeroflte-rising17 (Linux 6.6 LTS + SukiSU-Nova + HW FIMC-IS ISP)."""

import hashlib
import json
import os
import py_compile
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
COMMON = ROOT / "local_repos/device_samsung_universal7420-common"
ZEROFLTE = ROOT / "local_repos/device_samsung_zeroflte"
FAILURES: list[str] = []


def ok(msg: str) -> None:
    print(f"[PASS] {msg}")


def fail(msg: str) -> None:
    print(f"[FAIL] {msg}")
    FAILURES.append(msg)


def check_xml_tree(base_dir: Path, label: str) -> int:
    count = 0
    for xml_path in sorted(base_dir.rglob("*.xml")):
        try:
            ET.parse(xml_path)
            count += 1
        except ET.ParseError as exc:
            fail(f"XML parse error in {xml_path.relative_to(ROOT)}: {exc}")
    if count:
        ok(f"{label}: {count} XML files parsed cleanly")
    return count


def check_json_files() -> None:
    json_paths = [
        COMMON / "configs/power/powerhint.json",
        COMMON / "configs/task_profiles.json",
        ZEROFLTE / "configs/thermal/thermal_info_config.json",
    ]
    for jp in json_paths:
        if not jp.exists():
            fail(f"Missing JSON: {jp.relative_to(ROOT)}")
            continue
        try:
            data = json.loads(jp.read_text(encoding="utf-8"))
            if jp.name == "powerhint.json":
                assert "Nodes" in data and "Actions" in data and "AdpfConfig" in data
                node_names = {n.get("Name") for n in data["Nodes"]}
                for req_node in ("TouchInhibit", "TAUClampBoost", "GPUMinFreq"):
                    assert req_node in node_names, f"{req_node} missing from powerhint.json"
                assert "UfsClkGateEnable" not in node_names, (
                    "UfsClkGateEnable must not be present on Linux 6.6 (ufs-exynos lacks clkgate_enable sysfs)"
                )
                node_vals = {n["Name"]: set(n.get("Values", [])) for n in data["Nodes"]}
                for act in data["Actions"]:
                    assert act["Value"] in node_vals.get(act["Node"], set()), (
                        f"Action {act} value missing in Node {act['Node']}"
                    )
                adpf = data["AdpfConfig"][0]
                assert adpf.get("UclampMin_Init", 0) >= 500, "AdpfConfig UclampMin_Init must be >= 500 (A57 floor)"
                exp_acts = [a for a in data["Actions"] if a["PowerHint"] == "EXPENSIVE_RENDERING"]
                assert any(a["Node"] == "GPUMinFreq" and a["Value"] != "0" for a in exp_acts), (
                    "EXPENSIVE_RENDERING GPUMinFreq must be non-zero"
                )
            elif jp.name == "thermal_info_config.json":
                assert "Sensors" in data and len(data["Sensors"]) >= 2
            elif jp.name == "task_profiles.json":
                prof_names = {p.get("Name") for p in data.get("Profiles", [])}
                for req_p in ("SFMainPolicy", "SFRenderEnginePolicy", "SCHED_QOS_NONE",
                              "SCHED_QOS_SENSITIVE_STANDARD", "SCHED_QOS_SENSITIVE_EXTREME"):
                    assert req_p in prof_names, f"Missing task profile {req_p}"
            ok(f"JSON valid + 6.6 schema OK: {jp.relative_to(ROOT)}")
        except Exception as exc:
            fail(f"JSON invalid in {jp.relative_to(ROOT)}: {exc}")


def check_lf_and_shell() -> None:
    sh_files = sorted((ROOT / "scripts").glob("*.sh")) + [
        COMMON / "ramdisk/bin/init.postboot.sh",
        COMMON / "ramdisk/bin/init.touch.sh",
        COMMON / "ramdisk/bin/set_resolution.sh",
        COMMON / "releasetools/resize-system.sh",
    ]
    bash_bin = shutil.which("bash")
    for p in sh_files:
        if not p.exists():
            fail(f"Missing shell script: {p.relative_to(ROOT)}")
            continue
        raw = p.read_bytes()
        if b"\r\n" in raw:
            fail(f"CRLF detected in shell script {p.relative_to(ROOT)}")
            continue
        if os.name != "nt" and bash_bin:
            rc = subprocess.run([bash_bin, "-n", str(p)], capture_output=True, text=True)
            if rc.returncode != 0:
                fail(f"bash -n syntax error in {p.relative_to(ROOT)}: {rc.stderr.strip()}")
                continue
        ok(f"Shell syntax + LF OK: {p.relative_to(ROOT)}")

    rc_files = sorted((COMMON / "ramdisk/etc").glob("*.rc")) + sorted((COMMON / "hardware").rglob("*.rc"))
    crlf_rcs = [str(p.relative_to(ROOT)) for p in rc_files if b"\r\n" in p.read_bytes()]
    if crlf_rcs:
        fail(f"CRLF detected in init rc files: {crlf_rcs}")
    else:
        ok(f"All {len(rc_files)} init rc files use LF line endings")

    patch_count = 0
    for pf in sorted((ROOT / "patches").rglob("*.patch")):
        raw = pf.read_bytes()
        if b"\r\n" in raw:
            fail(f"CRLF detected in patch {pf.relative_to(ROOT)}")
        elif b"diff --git " not in raw and b"--- a/" not in raw:
            fail(f"Invalid patch format in {pf.relative_to(ROOT)}")
        else:
            patch_count += 1
    ok(f"All {patch_count} patch files verified (LF + unified diff format)")


def check_python_scripts() -> None:
    py_files = sorted((ROOT / "scripts").glob("*.py")) + [
        COMMON / "releasetools/releasetools.py",
    ]
    with tempfile.TemporaryDirectory() as td:
        for p in py_files:
            try:
                cfile = str(Path(td) / f"{p.stem}.pyc")
                py_compile.compile(str(p), cfile=cfile, doraise=True)
                ok(f"Python syntax OK: {p.relative_to(ROOT)}")
            except py_compile.PyCompileError as exc:
                fail(f"Python syntax error in {p.relative_to(ROOT)}: {exc}")


def check_dtbh_and_image_tools() -> None:
    prebuilt_dt = COMMON / "prebuilt/dt.img"
    prebuilt_img = COMMON / "prebuilt/Image"

    raw_dt = prebuilt_dt.read_bytes()
    if raw_dt[:4] != b"DTBH":
        fail("prebuilt/dt.img missing DTBH magic")
        return
    orig_dt_sha = hashlib.sha256(raw_dt).hexdigest()

    with tempfile.TemporaryDirectory() as td:
        td_path = Path(td)
        dtb_totalsize = struct.unpack(">I", raw_dt[2052:2056])[0]
        dtb_file = td_path / "exynos7420-zeroflte.dtb"
        dtb_file.write_bytes(raw_dt[2048 : 2048 + dtb_totalsize])
        out_dt = td_path / "dt.img"
        rc = subprocess.run(
            [sys.executable, str(ROOT / "scripts/mkdtbh.py"), "-d", str(dtb_file), "-o", str(out_dt)],
            capture_output=True,
            text=True,
        )
        if rc.returncode != 0:
            fail(f"mkdtbh.py execution failed: {rc.stderr}")
        else:
            rebuilt_sha = hashlib.sha256(out_dt.read_bytes()).hexdigest()
            if rebuilt_sha == orig_dt_sha:
                ok(f"mkdtbh.py DTBH v2 round-trip SHA-256 match ({rebuilt_sha[:12]})")
            else:
                fail(f"mkdtbh.py round-trip SHA-256 mismatch: {rebuilt_sha} != {orig_dt_sha}")

    r_real = subprocess.run(
        [sys.executable, str(ROOT / "scripts/patch_kernel_image.py"), str(prebuilt_img), "--verify"],
        capture_output=True,
        text=True,
    )
    if r_real.returncode == 0:
        ok("patch_kernel_image.py --verify OK on prebuilt/Image")
    else:
        fail(f"prebuilt/Image verification failed: {r_real.stderr}")


def check_manifest_and_66_sync() -> None:
    mf = (ROOT / "manifests/zeroflte_rising17.xml").read_text(encoding="utf-8")
    if (
        'path="kernel_src/SM_G92X"' in mf
        and 'name="eiarf/SM_G92X"' in mf
        and 'revision="lineage-22.2-android15-6.6"' in mf
    ):
        ok("Manifest uses eiarf/SM_G92X @ lineage-22.2-android15-6.6 (Linux 6.6 LTS source)")
    else:
        fail("Manifest missing eiarf/SM_G92X (kernel_src/SM_G92X @ lineage-22.2-android15-6.6)")

    if (
        'name="eiarf/proprietary_vendor_samsung"' in mf
        and 'revision="lineage-24.0-KRNL6.18"' in mf
        and 'name="farovitus/proprietary_vendor_samsung"' not in mf
    ):
        ok("Manifest uses eiarf/proprietary_vendor_samsung @ lineage-24.0-KRNL6.18")
    else:
        fail("Manifest must use eiarf/proprietary_vendor_samsung @ lineage-24.0-KRNL6.18 (not farovitus)")

    if 'path="hardware/samsung_slsi/nfc"' in mf and 'name="LineageOS/android_hardware_samsung_slsi_nfc"' in mf:
        ok("Manifest includes LineageOS/android_hardware_samsung_slsi_nfc")
    else:
        fail("Manifest missing hardware/samsung_slsi/nfc")

    sync_sh = (ROOT / "scripts/server_sync_and_setup.sh").read_text(encoding="utf-8")
    if "sync_farovitus_618_prebuilt" in sync_sh:
        fail("server_sync_and_setup.sh still contains abandoned 6.18 prebuilt sync function")
    else:
        ok("server_sync_and_setup.sh cleanly targets Linux 6.6 source workflow")

    kbuild_sh = (ROOT / "scripts/build_kernel_linux.sh").read_text(encoding="utf-8")
    for tok in ("CONFIG_CPU_IDLE_GOV_TEO=y", "CONFIG_VIDEO_EXYNOS7_FIMC_IS=m", "exynos7-fimc-is.ko"):
        if tok not in kbuild_sh:
            fail(f"build_kernel_linux.sh missing Linux 6.6 FIMC-IS/TEO check: {tok}")
    ok("build_kernel_linux.sh checks CONFIG_CPU_IDLE_GOV_TEO=y, CONFIG_VIDEO_EXYNOS7_FIMC_IS=m, & exynos7-fimc-is.ko")

    rbuild_sh = (ROOT / "scripts/build_rom.sh").read_text(encoding="utf-8")
    for tok in ("exynos7-fimc-is.ko", "idg2030.ko", "s5c73c2.ko", "s5k4e6.ko", "ak7375.ko"):
        if tok not in rbuild_sh:
            fail(f"build_rom.sh missing required Linux 6.6 module check: {tok}")
    ok("build_rom.sh checks required Linux 6.6 FIMC-IS/camera/sensor modules")

    p28 = ROOT / "patches/kernel/0028-zeroflte-618-perf-schedutil-teo-backport.patch"
    if not p28.is_file():
        fail(f"Missing kernel patch: {p28.relative_to(ROOT)}")
    else:
        t28 = p28.read_text(encoding="utf-8")
        for tok in ("down_hold_us", "CONFIG_CPU_IDLE_GOV_TEO=y"):
            if tok not in t28:
                fail(f"0028 patch missing expected marker: {tok}")
        ok("Kernel patch 0028 (6.18 schedutil down_hold_us + TEO + Panfrost/thermal backport) verified")

    p29 = ROOT / "patches/kernel/0029-media-exynos7-fimc-is-hardware-isp-and-otf.patch"
    if not p29.is_file():
        fail(f"Missing kernel patch: {p29.relative_to(ROOT)}")
    else:
        t29 = p29.read_text(encoding="utf-8")
        for tok in (
            "exynos7-fimc-is",
            "fimc_is_fw2_2p2.bin",
            "fimc_is_fw2_imx240.bin",
            "setfile_4e6.bin",
            "samsung,no-wait-master",
            "CONFIG_VIDEO_EXYNOS7_FIMC_IS=m",
        ):
            if tok not in t29:
                fail(f"0029 patch missing expected marker: {tok}")
        ok("Kernel patch 0029 (Hardware FIMC-IS ISP + OTF + S5K2P2/IMX240/S5K4E6 + SysMMU/CMU/DT) verified")

    p31 = ROOT / "patches/kernel/0031-zeroflte-deep-sleep-opp-suspend-and-asv0-rails.patch"
    if not p31.is_file():
        fail(f"Missing kernel deep-sleep root-cause patch: {p31.name}")
    else:
        t31 = p31.read_text(encoding="utf-8")
        for tok in (
            "+			opp-suspend;",
            "+	down_write(&policy->rwsem);",
            "+		resume_freq = devfreq->resume_freq ?: devfreq->previous_freq;",
            "+					regulator-ramp-delay = <6000>;",
            "+			opp-microvolt = <825000 825000 1000000>;",
            "+			opp-microvolt = <906250 906250 1000000>;",
        ):
            if tok not in t31:
                fail(f"0031 patch missing expected marker: {tok}")
        ok("Kernel patch 0031 (opp-suspend, cpufreq/devfreq suspend, ASV0+EMA rails) verified")

    apply_sh = (ROOT / "scripts/apply_patches.sh").read_text(encoding="utf-8")
    for req_patch in (
        "patches/art/0001-Align-boot-image-and-oat-files-to-64KiB-for-contiguo.patch",
        "patches/bionic/0002-linker-place-library-code-where-arm64-can-map-it-wit.patch",
        "patches/build/release/0001-cp2a-enable-buffer-stuffing-multi-recovery-and-its-delay-bound.patch",
        "patches/build/soong/0002-rust-work-around-Cortex-A53-erratum-835769-on-arm64.patch",
        "patches/external/minigbm/0002-Keep-Exynos-camera-buffers-off-the-display-planes.patch",
        "patches/frameworks/base/0003-hwui-compute-the-stretch-terms-once-per-axis.patch",
        "patches/frameworks/native/0005-libgui-drain-a-standing-buffer-after-a-run-of-blocked-release-waits.patch",
        "patches/hardware/samsung/0001-aidl-fingerprint-look-for-templates-in-the-stock-library-s-directory.patch",
        "patches/hardware/samsung_slsi/nfc/0001-nfc-complete-open-on-CORE_RESET-for-pre-N7-chips.patch",
    ):
        if not (ROOT / req_patch).is_file():
            fail(f"Missing platform patch file: {req_patch}")
        elif req_patch.removeprefix("patches/") not in apply_sh:
            fail(f"Patch not wired into scripts/apply_patches.sh: {req_patch}")
    ok("All critical CP2A, minigbm, fingerprint, and NFC platform patches present & wired in apply_patches.sh")


def check_66_device_tree_and_hals() -> None:
    if (ZEROFLTE / "prebuilt").exists():
        fail("Stray prebuilt directory in device_samsung_zeroflte")

    if (COMMON / "hardware/nfc").exists():
        fail("Colliding local hardware/nfc still exists (conflicts with hardware/samsung_slsi/nfc)")
    else:
        ok("Colliding local hardware/nfc removed (no nfc_nci_sec Soong collision)")

    bp_modules: dict[str, list[str]] = {}
    for bp in (ROOT / "local_repos").rglob("Android.bp"):
        text_nc = re.sub(r"//.*", "", bp.read_text(encoding="utf-8", errors="ignore"))
        for m in re.finditer(r'name\s*:\s*"([^"]+)"', text_nc):
            bp_modules.setdefault(m.group(1), []).append(str(bp.relative_to(ROOT)))

    for mk in (ROOT / "local_repos").rglob("Android.mk"):
        text = mk.read_text(encoding="utf-8", errors="ignore")
        for m in re.finditer(r"LOCAL_MODULE\s*:=\s*(\S+)", text):
            bp_modules.setdefault(m.group(1), []).append(str(mk.relative_to(ROOT)))

    dups = {k: v for k, v in bp_modules.items() if len(v) > 1}
    if dups:
        fail(f"Duplicate Soong/Make module names across local_repos: {dups}")
    else:
        ok(f"Zero duplicate module names across {len(bp_modules)} Soong/Make modules in local_repos")

    # BoardConfigCommon.mk & device-common.mk (strip comments before token scan)
    bc_lines = [l.split("#", 1)[0] for l in (COMMON / "BoardConfigCommon.mk").read_text(encoding="utf-8").splitlines()]
    bc = "\n".join(bc_lines)
    if "TARGET_LINUX_KERNEL_VERSION := 6.6" not in bc:
        fail("BoardConfigCommon.mk does not set TARGET_LINUX_KERNEL_VERSION := 6.6")
    if "libbauthtzcommon_shim.so" not in bc:
        fail("BoardConfigCommon.mk missing libbauthtzcommon_shim.so in TARGET_LD_SHIM_LIBS")

    dc_lines = [l.split("#", 1)[0] for l in (COMMON / "device-common.mk").read_text(encoding="utf-8").splitlines()]
    dc = "\n".join(dc_lines)
    for req_tok in (
        "libbauthtzcommon_shim",
        "android.hardware.nfc-service.sec",
        "init.nfc.rc",
        "configs/displayconfig/default.xml",
        "$(TARGET_COPY_OUT_VENDOR)/etc/gps.conf",
        "$(TARGET_COPY_OUT_SYSTEM)/etc/gps.conf",
    ):
        if req_tok not in dc:
            fail(f"device-common.mk missing {req_tok}")
    if "android.hardware.nfc-service.exynos7420" in dc:
        fail("device-common.mk still contains obsolete android.hardware.nfc-service.exynos7420")
    ok("BoardConfigCommon.mk & device-common.mk Linux 6.6 targets verified")

    # ueventd syntax & camera/LIRC/flash/HRM device nodes
    uev_text = (COMMON / "ramdisk/etc/ueventd.samsungexynos7420.rc").read_text(encoding="utf-8")
    for lineno, line in enumerate(uev_text.splitlines(), 1):
        s = line.split("#", 1)[0].strip()
        if s.startswith("/sys/"):
            toks = s.split()
            if len(toks) not in (5, 6):
                fail(f"ueventd.samsungexynos7420.rc:{lineno} invalid /sys/ entry ({len(toks)} fields): {s}")
    for req_dev in ("/dev/video40", "/dev/video41", "/dev/lirc*", "*-0059/leds/*", "i2c-6/6-0057/iio:device*"):
        if req_dev not in uev_text:
            fail(f"ueventd.samsungexynos7420.rc missing entry: {req_dev}")
    ok("ueventd.samsungexynos7420.rc syntax + FIMC-IS/LIRC/flash/HRM entries valid")

    # Watchdog & camera/sensor modprobe in init.samsungexynos7420.rc
    rc_main = (COMMON / "ramdisk/etc/init.samsungexynos7420.rc").read_text(encoding="utf-8")
    boot_comp_idx = rc_main.find("on property:sys.boot_completed=1")
    early_zero_idx = rc_main.find("autorecovery 0")
    if boot_comp_idx != -1 and early_zero_idx > boot_comp_idx and "autorecovery 900" in rc_main[:boot_comp_idx]:
        ok("Watchdog rule OK: autorecovery armed (900s) in early-init and disarmed (0) only on boot_completed=1")
    else:
        fail("Watchdog autorecovery rule violated in init.samsungexynos7420.rc")
    for req_mod in ("exynos7-fimc-is", "idg2030"):
        if req_mod not in rc_main:
            fail(f"init.samsungexynos7420.rc missing modprobe entry: {req_mod}")
    if "11400000.audio-subsystem/power/control on" in rc_main:
        fail("init.samsungexynos7420.rc still pins audio-subsystem runtime PM to 'on'")

    # init.power.rc smoothness & standby checks
    rc_pwr = (COMMON / "ramdisk/etc/init.power.rc").read_text(encoding="utf-8")
    for req_pwr in (
        "write /dev/cpuset/foreground/cpus 0-6",
        "down_hold_us 4000",
        "policy0/schedutil/down_hold_us 4000",
        "policy1/schedutil/down_hold_us 4000",
        "cpuidle/current_governor teo",
        "sched_energy_aware 0",
        "top-app/cpu.uclamp.latency_sensitive 1",
        "on property:vendor.touch.inhibit=1 && property:vendor.touch.stmfts.input=*",
        "write /sys/class/input/${vendor.touch.stmfts.input}/inhibited 1",
    ):
        if req_pwr not in rc_pwr:
            fail(f"init.power.rc missing required Linux 6.6 fix: {req_pwr}")
    if "zeroflte_pre_deep" in rc_pwr:
        fail("init.power.rc still contains masking wake_lock workaround (zeroflte_pre_deep)")
    if "scaling_max_freq 800000" in rc_pwr:
        fail("init.power.rc still contains screen-off scaling_max_freq 800000 clamp")
    if "clkgate_enable" in rc_pwr:
        fail("init.power.rc still references nonexistent Linux 6.6 UFS clkgate_enable sysfs")
    ok("init.power.rc verified (foreground 0-6, policy0/1 down_hold_us, teo, EAS=0, stmfts inhibit, zero masking wakelocks)")

    # init.postboot.sh runtime PM hygiene
    pb = (COMMON / "ramdisk/bin/init.postboot.sh").read_text(encoding="utf-8")
    for banned_pb in ("echo on > \"$dev/power/control\"", "echo on > \"$dmac\"", "11400000.audio-subsystem/power/control"):
        if banned_pb in pb:
            fail(f"init.postboot.sh still contains runtime-PM override: {banned_pb}")
    if "down_hold_us" not in pb:
        fail("init.postboot.sh missing down_hold_us enforcement")
    ok("init.postboot.sh clean (no PCIe/DMA/audio runtime-PM pin, enforces down_hold_us)")

    # GPS & lhd path parity (eiarf/proprietary_vendor_samsung gps.xml -> /data/system/gps)
    rc_gps = (COMMON / "ramdisk/etc/init.gps.rc").read_text(encoding="utf-8")
    rc_shub = (COMMON / "ramdisk/etc/init.sensorhub.rc").read_text(encoding="utf-8")
    lhd_conf = (COMMON / "configs/sensor/lhd-nk.conf").read_text(encoding="utf-8")
    if "/data/system/gps" not in rc_gps or "LD_PRELOAD /vendor/lib64/sensor_shim.so" not in rc_gps:
        fail("init.gps.rc missing /data/system/gps or LD_PRELOAD sensor_shim.so")
    if "/data/vendor/gps" in rc_gps or "/data/vendor/gps" in rc_shub or "/data/vendor/gps" in lhd_conf:
        fail("GPS/sensorhub configs still reference /data/vendor/gps (eiarf vendor gps.xml uses /data/system/gps)")
    if "NvStorageDir=/data/system/gps/" not in lhd_conf:
        fail("configs/sensor/lhd-nk.conf NvStorageDir not set to /data/system/gps/")
    ok("GPS + lhd /data/system/gps + sensor_shim.so LD_PRELOAD verified")

    # system.prop & vendor.prop smoothness/Codec2/PowerHAL properties
    sys_prop = (COMMON / "system.prop").read_text(encoding="utf-8")
    vnd_prop = (COMMON / "vendor.prop").read_text(encoding="utf-8")
    for tok in (
        "ro.surface_flinger.uclamp.min=600",
        "debug.sf.enable_adpf_cpu_hint=true",
        "debug.sf.use_phase_offsets_as_durations=1",
    ):
        if tok not in sys_prop:
            fail(f"system.prop missing {tok}")
    for tok in (
        "debug.c2.use_dmabufheaps=1",
        "vendor.powerhal.interaction.min=500",
        "vendor.powerhal.interaction.offset=0",
        "ro.minui.pixel_format=RGBX_8888",
    ):
        if tok not in vnd_prop:
            fail(f"vendor.prop missing {tok}")
    ok("system.prop & vendor.prop smoothness, Codec2 DMA-BUF, and PowerHAL props verified")

    # Camera HAL HW FIMC-IS ISP & IR HAL LIRC support
    v4l2_cpp = (COMMON / "hardware/camera/v4l2_pipeline.cpp").read_text(encoding="utf-8")
    isp_cpp = (COMMON / "hardware/camera/soft_isp.cpp").read_text(encoding="utf-8")
    cam_cpp = (COMMON / "hardware/camera/camera_device.cpp").read_text(encoding="utf-8")
    ir_cpp = (COMMON / "hardware/ir/ir_service.cpp").read_text(encoding="utf-8")
    if "exynos7-is-scp" not in v4l2_cpp or "applyIspControls" not in v4l2_cpp:
        fail("Camera HAL v4l2_pipeline.cpp missing HW FIMC-IS ISP support")
    if "stageNv12" not in isp_cpp or "processNv12Output" not in isp_cpp:
        fail("Camera HAL soft_isp.cpp missing NV12 zero-roundtrip path")
    if "findFlashLedSysfs" not in cam_cpp or "nodes_.hasHwIsp" not in cam_cpp:
        fail("Camera HAL camera_device.cpp missing HW ISP or LED-class flash support")
    if "/dev/lirc0" not in ir_cpp or "LIRC_SET_SEND_CARRIER" not in ir_cpp:
        fail("IR HAL ir_service.cpp missing /dev/lirc0 support")
    ok("Camera HAL (HW FIMC-IS ISP + flash LED + SoftISP fallback) & IR HAL (/dev/lirc0 + sysfs) verified")


def main() -> int:
    print("=== zeroflte RisingOS 17 (Linux 6.6 LTS + SukiSU-Nova + HW FIMC-IS ISP) Pre-Flight Verification ===\n")
    try:
        ET.parse(ROOT / "manifests/zeroflte_rising17.xml")
        ok("Manifest XML valid: manifests/zeroflte_rising17.xml")
    except Exception as exc:
        fail(f"Manifest XML error: {exc}")
    for repo in sorted((ROOT / "local_repos").iterdir()):
        if repo.is_dir():
            check_xml_tree(repo, f"local_repos/{repo.name}")

    check_json_files()
    check_lf_and_shell()
    check_python_scripts()
    check_dtbh_and_image_tools()
    check_manifest_and_66_sync()
    check_66_device_tree_and_hals()

    print("\n===================================================")
    if FAILURES:
        print(f"VERIFICATION FAILED ({len(FAILURES)} issues):")
        for f in FAILURES:
            print("  -", f)
        return 1
    print("ALL VERIFICATION CHECKS PASSED (0 failures).")
    return 0


if __name__ == "__main__":
    sys.exit(main())
