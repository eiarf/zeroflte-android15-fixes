#!/system/bin/sh
MODDIR=${0%/*}
LOG=/data/local/tmp/s6_kernel_tune.log
exec >> "$LOG" 2>&1
echo "$(date '+%Y-%m-%d %H:%M:%S') start"
i=0
while [ "$(getprop sys.boot_completed)" != "1" ] && [ "$i" -lt 90 ]; do sleep 1; i=$((i+1)); done
sleep 4
BAK=/data/local/tmp/s6_kernel_tune_before.txt
[ -f "$BAK" ] || : > "$BAK"
for p in \
  /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor \
  /sys/devices/system/cpu/cpu0/cpufreq/scaling_min_freq \
  /sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq \
  /sys/devices/system/cpu/cpu0/cpufreq/interactive/hispeed_freq \
  /sys/devices/system/cpu/cpu0/cpufreq/interactive/timer_rate \
  /sys/devices/system/cpu/cpu4/cpufreq/scaling_governor \
  /sys/devices/system/cpu/cpu4/cpufreq/scaling_min_freq \
  /sys/devices/system/cpu/cpu4/cpufreq/scaling_max_freq \
  /sys/devices/system/cpu/cpu4/cpufreq/interactive/hispeed_freq \
  /sys/devices/system/cpu/cpu4/cpufreq/interactive/timer_rate \
  /sys/block/sda/queue/scheduler \
  /sys/block/sda/queue/read_ahead_kb \
  /sys/block/sdb/queue/scheduler \
  /sys/block/sdb/queue/read_ahead_kb \
  /sys/block/sdc/queue/scheduler \
  /sys/block/sdc/queue/read_ahead_kb \
  /proc/sys/vm/swappiness \
  /proc/sys/vm/vfs_cache_pressure \
  /proc/sys/vm/min_free_kbytes \
  /proc/sys/vm/extra_free_kbytes \
  /proc/sys/vm/dirty_ratio \
  /proc/sys/vm/dirty_background_ratio; do
  if [ -r "$p" ] && ! grep -q "^$p=" "$BAK" 2>/dev/null; then
    echo "$p=$(cat "$p")" >> "$BAK"
  fi
done
chmod 644 "$BAK"
echo "backup ready $(wc -l < "$BAK") lines"
setv() {
  if [ -e "$1" ] && [ -w "$1" ]; then
    echo "$2" > "$1"
    r=$?
    echo "set $1=$2 rc=$r"
  else
    echo "skip $1 (missing/ro)"
  fi
}
# CPU: v1.1 minimal (big cap 2000MHz, rest stock)
setv /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor interactive
setv /sys/devices/system/cpu/cpu0/cpufreq/scaling_min_freq 400000
setv /sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq 1500000
setv /sys/devices/system/cpu/cpu0/cpufreq/interactive/hispeed_freq 1104000
setv /sys/devices/system/cpu/cpu0/cpufreq/interactive/timer_rate 20000
setv /sys/devices/system/cpu/cpu4/cpufreq/scaling_governor interactive
setv /sys/devices/system/cpu/cpu4/cpufreq/scaling_min_freq 800000
setv /sys/devices/system/cpu/cpu4/cpufreq/scaling_max_freq 2000000
setv /sys/devices/system/cpu/cpu4/cpufreq/interactive/hispeed_freq 1400000
setv /sys/devices/system/cpu/cpu4/cpufreq/interactive/timer_rate 20000
for d in sda sdb sdc; do
  setv /sys/block/$d/queue/scheduler cfq
  setv /sys/block/$d/queue/read_ahead_kb 256
done
# No-Google VM: favor RAM over zram swap churn now that GMS/GSF/Play are removed
setv /proc/sys/vm/swappiness 60
echo "verify: little gov=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2>/dev/null) max=$(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_max_freq 2>/dev/null) hi=$(cat /sys/devices/system/cpu/cpu0/cpufreq/interactive/hispeed_freq 2>/dev/null) tr=$(cat /sys/devices/system/cpu/cpu0/cpufreq/interactive/timer_rate 2>/dev/null)"
echo "verify: big gov=$(cat /sys/devices/system/cpu/cpu4/cpufreq/scaling_governor 2>/dev/null) max=$(cat /sys/devices/system/cpu/cpu4/cpufreq/scaling_max_freq 2>/dev/null) hi=$(cat /sys/devices/system/cpu/cpu4/cpufreq/interactive/hispeed_freq 2>/dev/null) tr=$(cat /sys/devices/system/cpu/cpu4/cpufreq/interactive/timer_rate 2>/dev/null)"
echo "verify: sda sched=$(cat /sys/block/sda/queue/scheduler 2>/dev/null) ra=$(cat /sys/block/sda/queue/read_ahead_kb 2>/dev/null) swappiness=$(cat /proc/sys/vm/swappiness 2>/dev/null)"
echo "$(date '+%Y-%m-%d %H:%M:%S') done"
