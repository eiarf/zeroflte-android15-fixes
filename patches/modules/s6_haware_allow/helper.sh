#!/system/bin/sh
export $(tr '\0' '\n' < /proc/$(pidof zygote64)/environ | grep -E '^(BOOTCLASSPATH|DEX2OATBOOTCLASSPATH|ANDROID_ROOT|ANDROID_DATA)=')
echo u:r:shell:s0 > /proc/self/attr/current 2>/dev/null
CLASSPATH=/data/local/tmp/haware-allow.dex app_process /system/bin HawareAllow 10070 10080
