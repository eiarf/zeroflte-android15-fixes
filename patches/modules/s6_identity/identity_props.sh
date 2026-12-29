#!/system/bin/sh
# Identity spoof v2.0: consistent Google-certified profile HONOR Magic6 Pro (BVL-N49, HNBVL, MagicOS 8 / Android 14)
# Originals backed up at fix-20261229-identity-spoof/backup/. Manufacturer stays HONOR (HwThemeManager).
RP=/data/adb/ksu/bin/resetprop
[ -x "$RP" ] || exit 0

FP="HONOR/BVL-N49/HNBVL:14/HONORBVL-N49/8.0.0.200C185E2R2P2:user/release-keys"

$RP ro.product.model "BVL-N49"
$RP ro.product.brand "HONOR"
$RP ro.product.manufacturer "HONOR"
$RP ro.product.name "BVL-N49"
$RP ro.product.device "HNBVL"
$RP ro.product.system.brand "HONOR"
$RP ro.product.system.model "BVL-N49"
$RP ro.product.system.name "BVL-N49"
$RP ro.product.system.device "HNBVL"
$RP ro.product.system.manufacturer "HONOR"
$RP ro.product.vendor.brand "HONOR"
$RP ro.product.vendor.model "BVL-N49"
$RP ro.product.vendor.name "BVL-N49"
$RP ro.product.vendor.device "HNBVL"
$RP ro.product.vendor.manufacturer "HONOR"
$RP ro.product.odm.brand "HONOR"
$RP ro.product.odm.model "BVL-N49"
$RP ro.product.odm.name "BVL-N49"
$RP ro.product.odm.device "HNBVL"
$RP ro.product.odm.manufacturer "HONOR"
$RP ro.product.odm_dlkm.brand "HONOR"
$RP ro.product.odm_dlkm.model "BVL-N49"
$RP ro.product.odm_dlkm.name "BVL-N49"
$RP ro.product.odm_dlkm.device "HNBVL"
$RP ro.product.odm_dlkm.manufacturer "HONOR"
$RP ro.product.product.brand "HONOR"
$RP ro.product.product.model "BVL-N49"
$RP ro.product.product.name "BVL-N49"
$RP ro.product.product.device "HNBVL"
$RP ro.product.product.manufacturer "HONOR"
$RP ro.product.system_ext.brand "HONOR"
$RP ro.product.system_ext.model "BVL-N49"
$RP ro.product.system_ext.name "BVL-N49"
$RP ro.product.system_ext.device "HNBVL"
$RP ro.product.system_ext.manufacturer "HONOR"
$RP ro.config.marketing_name "HONOR Magic6 Pro"
$RP ro.config.cpu_info_display "Snapdragon 8 Gen 3"
$RP ro.build.id "HONORBVL-N49"
$RP ro.build.product "BVL-N49"
$RP ro.build.display.id "BVL-N49 8.0.0.200(C185E2R2P2)"
$RP ro.honor.build.display.id "BVL-N49 8.0.0.200(C185E2R2P2)"
$RP ro.build.version.incremental "8.0.0.200C185E2R2P2"
$RP ro.honor.build.version.incremental "8.0.0.200C185E2R2P2"
$RP ro.build.description "BVL-N49-user 8.0.0 HONORBVL-N49 200C185E2R2P2 release-keys"
$RP ro.build.fingerprint "$FP"
$RP ro.honor.build.fingerprint "$FP"

$RP ro.debuggable 0
$RP ro.secure 1
$RP ro.boot.flash.locked 1

setprop persist.sys.hyperhold.permanently.closed 1