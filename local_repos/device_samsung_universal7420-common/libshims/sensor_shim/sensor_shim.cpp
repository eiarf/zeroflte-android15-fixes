
#include <dlfcn.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <sys/eventfd.h>
#include <unistd.h>

namespace android {

	extern "C" void _ZN7android8String16aSEOS0_();
	extern "C" void _ZN7android8String16aSEOS0_(){}

	extern "C" void _ZN7android8String16C1EOS0_();
	extern "C" void _ZN7android8String16C1EOS0_(){}

	extern "C" void _ZN7android9SingletonINS_13SensorManagerEE5sLockE();
	extern "C" void _ZN7android9SingletonINS_13SensorManagerEE5sLockE(){}

	extern "C" void _ZN7android9SingletonINS_13SensorManagerEE9sInstanceE();
	extern "C" void _ZN7android9SingletonINS_13SensorManagerEE9sInstanceE(){}

	extern "C" void _ZN7android13SensorManager16createEventQueueEv();
	extern "C" void _ZN7android13SensorManager16createEventQueueEv(){}

	extern "C" void _ZN7android13SensorManagerC1Ev();
	extern "C" void _ZN7android13SensorManagerC1Ev(){}

	// Non-trivial wrapper matching android::sp<SensorEventQueue> AAPCS64 sret (x8) ABI.
	struct FakeEventQueueSp {
		void* ptr;
		FakeEventQueueSp() : ptr(nullptr) {}
		FakeEventQueueSp(const FakeEventQueueSp& other) : ptr(other.ptr) {}
		~FakeEventQueueSp() {}
	};

	static int getIdleEventFd() {
		static int sIdleFd = -1;
		if (sIdleFd < 0) {
			sIdleFd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
		}
		return sIdleFd;
	}

	// Vendor gpsd links libsensor-mod.so whose SensorManager tries /dev/vndbinder
	// for "sensorservice" (only present on /dev/binder) and aborts in assertStateLocked().
	// Provide an empty SensorManager + epollable idle SensorEventQueue so gpsd's
	// NdkSensorsStart/Resume/Suspend run cleanly with zero active sensors and no binder stall.
	extern "C" void* _ZN7android13SensorManager21getInstanceForPackageERKNS_8String16E(const void*) {
		alignas(64) static uint8_t sDummySensorManager[256] = {};
		return sDummySensorManager;
	}

	extern "C" ssize_t _ZN7android13SensorManager13getSensorListEPPKPKNS_6SensorE(void*, const void* const** list) {
		if (list) {
			*list = nullptr;
		}
		return 0;
	}

	extern "C" const void* _ZN7android13SensorManager16getDefaultSensorEi(void*, int) {
		return nullptr;
	}

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreturn-type-c-linkage"
	extern "C" FakeEventQueueSp _ZN7android13SensorManager16createEventQueueENS_7String8Ei(void*, void*, int) {
		return FakeEventQueueSp();
	}

	extern "C" FakeEventQueueSp _ZN7android13SensorManager16createEventQueueENS_7String8EiNS_8String16E(void*, void*, int, void*) {
		return FakeEventQueueSp();
	}
#pragma clang diagnostic pop

	extern "C" int _ZNK7android16SensorEventQueue5getFdEv(const void*) {
		return getIdleEventFd();
	}

	extern "C" int32_t _ZNK7android16SensorEventQueue12enableSensorEPKNS_6SensorE(const void*, const void*) {
		return 0;
	}

	extern "C" int32_t _ZNK7android16SensorEventQueue13disableSensorEPKNS_6SensorE(const void*, const void*) {
		return 0;
	}

	extern "C" int32_t _ZNK7android16SensorEventQueue12setEventRateEPKNS_6SensorEl(const void*, const void*, long) {
		return 0;
	}

	extern "C" ssize_t _ZN7android16SensorEventQueue4readEP12ASensorEventm(void*, void*, size_t) {
		return 0;
	}

	// libsensor-mod (gpsd) only takes these two from libpermission, a
	// system library vendor code can't load on Android 17. No AppOps
	// op maps to its permission.
	extern "C" void _ZN7android13AppOpsManagerC1Ev(void *);
	extern "C" void _ZN7android13AppOpsManagerC1Ev(void *){}

	extern "C" int32_t _ZN7android13AppOpsManager18permissionToOpCodeERKNS_8String16E(void *, const void *);
	extern "C" int32_t _ZN7android13AppOpsManager18permissionToOpCodeERKNS_8String16E(void *, const void *){ return -1; }

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wreturn-type-c-linkage"
	extern "C" FakeEventQueueSp _ZN7android21IPermissionController11asInterfaceERKNS_2spINS_7IBinderEEE(const void *) {
		return FakeEventQueueSp();
	}
#pragma clang diagnostic pop

	// Fail fast instead of stalling /dev/vndbinder if any direct caller invokes waitForSensorService.
	extern "C" int32_t _ZN7android13SensorManager20waitForSensorServiceEPNS_2spINS_13ISensorServerEEE(void*) {
		return -ENODEV;
	}

}
