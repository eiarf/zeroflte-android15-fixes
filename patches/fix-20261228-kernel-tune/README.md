# s6_kernel_tune v1.1 (fix-20261228-kernel-tune)

Tuning minimal Exynos 7420 (CometKernel 3.10.108) berdasarkan inventaris live 2026-12-28 dan hasil suite kamera v15.

## Riwayat versi
- v1.0 (2026-12-28 14:23): big max 2000000, little hispeed 1200000, big hispeed 1500000, timer_rate 10000, read_ahead 512. Terbukti auto-run/persist pasca reboot 23:24-23:25, tetapi pada suite regresi kamera v15 (23:31-01:03) muncul tombstone_23: provider@2.5-service SIGABRT `FORTIFY: pthread_mutex_lock called on a destroyed mutex` di `ExynosCameraFrame::getFrameState()` dari `putBufferThread` (task 19, 01:02:30, saat stop/start cepat + iAware lowmem). Detail: `REGRESSION_v15_20261229.md`.
- v1.1 (2026-12-29 01:15): diturunkan - hispeed, timer_rate, read_ahead kembali ke stok; hanya menyisakan cap big max 2000 MHz.

## Inventaris stok sebelum tuning (live 2026-12-28 14:20, backup device 16 baris)
- Governor: interactive (cpu0-3 400000-1500000; cpu4-7 800000-2400000)
- interactive little: go_hispeed_load=70 hispeed_freq=1104000 timer_rate=20000
- interactive big: go_hispeed_load=75 hispeed_freq=1400000 timer_rate=20000
- I/O: sda/sdb/sdc cfq, read_ahead_kb=256, nr_requests=256 (rot=1)
- zRAM 2 GiB lz4, swappiness=100, vfs_cache_pressure=100, min_free=32768 (tidak diubah modul)
- Thermal: tz0 exynos-therm trip 75/80/85/90/95 C

## Perubahan v1.1
- cpu4-7 scaling_max_freq 2400000 -> 2000000 (cap termal; satu-satunya perubahan dari stok)
- little hispeed_freq 1104000 (stok), big hispeed_freq 1400000 (stok)
- timer_rate 20000 kedua cluster (stok)
- sda/sdb/sdc read_ahead_kb 256 (stok), scheduler cfq (stok)
- little min/max 400000/1500000 dan big min 800000 (stok); governor interactive (stok); zRAM/VM/thermal tidak diubah

## Catatan drift
- Pada v1.0 pasca reboot 23:25 nilai big max 2000000 sempat terverifikasi, namun sekitar 01:07 (setelah suite kamera berjalan) sysfs menunjukkan 2400000 kembali - kemungkinan di-override performance/perfd saat pemakaian kamera. Modul ini one-shot saat boot (bukan loop), jadi cap bisa tidak bertahan saat boost sistem. Dicatat jujur.

## Reversible
- Backup otomatis saat run pertama: /data/local/tmp/s6_kernel_tune_before.txt (tidak ditimpa jika sudah ada)
- Restore: sh /data/adb/modules/s6_kernel_tune/restore.sh
- Rollback total: rm -rf /data/adb/modules/s6_kernel_tune lalu reboot, atau restore.sh lalu hapus modul
- Log: /data/local/tmp/s6_kernel_tune.log
