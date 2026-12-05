#!/vendor/bin/sh
# Post-boot optimizations for Samsung Galaxy S6 (zeroflte) RisingOS Android 17 (Linux 6.6)
sleep 1

# 1. Disarm kernel autorecovery watchdog now that boot is complete
if [ -f /sys/module/dsh_esslog/parameters/autorecovery ]; then
    echo 0 > /sys/module/dsh_esslog/parameters/autorecovery
fi

# 2. Networking: BBR + FQ + ECN
echo fq > /proc/sys/net/core/default_qdisc 2>/dev/null || true
echo bbr > /proc/sys/net/ipv4/tcp_congestion_control 2>/dev/null || true
echo 1 > /proc/sys/net/ipv4/tcp_ecn 2>/dev/null || true

# 3. VM & UFS I/O tuning for 3GB RAM + Vanilla smoothness
for blk in /sys/block/sd*/queue/iostats; do
    [ -e "$blk" ] && echo 0 > "$blk" 2>/dev/null || true
done
echo 80 > /proc/sys/vm/swappiness
echo 0 > /proc/sys/vm/page-cluster
echo 80 > /proc/sys/vm/vfs_cache_pressure
if [ -f /proc/sys/vm/watermark_boost_factor ]; then
    echo 0 > /proc/sys/vm/watermark_boost_factor 2>/dev/null || true
fi

# 4. GPU Devfreq floor (266MHz idle; PowerHAL boosts to 350/544MHz on touch/launch)
if [ -f /sys/class/devfreq/14ac0000.gpu/min_freq ]; then
    echo 266000000 > /sys/class/devfreq/14ac0000.gpu/min_freq
fi

# 5. CPU Governor & Scheduler (Linux 6.6 + backported schedutil down_hold_us + teo cpuidle)
for pol in /sys/devices/system/cpu/cpufreq/policy*; do
    if [ -f "$pol/scaling_governor" ]; then
        echo schedutil > "$pol/scaling_governor" 2>/dev/null || true
    fi
done
for dh in \
    /sys/devices/system/cpu/cpufreq/schedutil/down_hold_us \
    /sys/devices/system/cpu/cpufreq/policy*/schedutil/down_hold_us; do
    if [ -f "$dh" ]; then
        echo 4000 > "$dh" 2>/dev/null || true
    fi
done
if [ -f /sys/devices/system/cpu/cpuidle/current_governor ]; then
    echo teo > /sys/devices/system/cpu/cpuidle/current_governor 2>/dev/null || true
fi
if [ -f /proc/sys/kernel/sched_energy_aware ]; then
    echo 0 > /proc/sys/kernel/sched_energy_aware 2>/dev/null || true
fi

# Policy0 (Cortex-A53 LITTLE): 400MHz..1.5GHz
[ -f /sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq ] && echo 400000 > /sys/devices/system/cpu/cpufreq/policy0/scaling_min_freq
[ -f /sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq ] && echo 1500000 > /sys/devices/system/cpu/cpufreq/policy0/scaling_max_freq

# Policy1 (Cortex-A57 big): 800MHz..2.1GHz (managed by 6.6 thermal zones + PowerHAL ADPF)
[ -f /sys/devices/system/cpu/cpufreq/policy1/scaling_min_freq ] && echo 800000 > /sys/devices/system/cpu/cpufreq/policy1/scaling_min_freq
[ -f /sys/devices/system/cpu/cpufreq/policy1/scaling_max_freq ] && echo 2100000 > /sys/devices/system/cpu/cpufreq/policy1/scaling_max_freq

# Keep Exynos7420 PSCI deep sleep active (do not pin PCIe/DMA/audio runtime PM on 6.6)
echo deep > /sys/power/mem_sleep 2>/dev/null || true

# 6. Runtime PM auto for camera & display power domains when idle
for dev in \
    /sys/bus/platform/devices/14000000.csis \
    /sys/bus/platform/devices/14010000.csis \
    /sys/bus/platform/devices/14020000.fimc-lite \
    /sys/bus/platform/devices/14030000.fimc-lite \
    /sys/bus/platform/devices/14370000.fimc-is \
    /sys/bus/platform/devices/105c4040.power-domain \
    /sys/bus/platform/devices/105c4140.power-domain \
    /sys/bus/platform/devices/105c4180.power-domain; do
    if [ -w "$dev/power/control" ]; then
        echo auto > "$dev/power/control" 2>/dev/null || true
    fi
done

# 7. Idle power & Doze tuning built into ROM (inline so init oneshot cgroup does not kill it):
#    disable background BLE/Wi-Fi always-scan, skip Doze motion polling (spi1.0 IRQs),
#    and enable cached app freezer.
w=0
while [ "$w" -lt 15 ]; do
    if /system/bin/service check settings 2>/dev/null | grep -q "found"; then
        break
    fi
    sleep 1
    w=$((w + 1))
done
/system/bin/settings put global wifi_scan_always_enabled 0 2>/dev/null || true
/system/bin/settings put global ble_scan_always_enabled 0 2>/dev/null || true
/system/bin/settings put global device_idle_constants \
    "light_after_inactive_to=60000,inactive_to=15000,sensing_to=0,locating_to=0,motion_inactive_to=0,idle_after_inactive_to=15000,idle_pending_to=30000,max_idle_pending_to=60000,quick_doze_delay_to=15000" \
    2>/dev/null || true
/system/bin/device_config put activity_manager_native_boot use_freezer true 2>/dev/null || true
