
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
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

	// libsensor-mod (gpsd) only takes these two from libpermission, a
	// system library vendor code can't load on Android 17. No AppOps
	// op maps to its permission.
	extern "C" void _ZN7android13AppOpsManagerC1Ev(void *);
	extern "C" void _ZN7android13AppOpsManagerC1Ev(void *){}

	extern "C" int32_t _ZN7android13AppOpsManager18permissionToOpCodeERKNS_8String16E(void *, const void *);
	extern "C" int32_t _ZN7android13AppOpsManager18permissionToOpCodeERKNS_8String16E(void *, const void *){ return -1; }

	extern "C" void* _ZN7android21IPermissionController11asInterfaceERKNS_2spINS_7IBinderEEE(const void *);
	extern "C" void* _ZN7android21IPermissionController11asInterfaceERKNS_2spINS_7IBinderEEE(const void *){ return nullptr; }

	// Guard libsensor-mod's waitForSensorService(sp<ISensorServer>*) against transient
	// binder failures that break out immediately and trigger assertStateLocked() SIGABRT.
	extern "C" int32_t _ZN7android13SensorManager20waitForSensorServiceEPNS_2spINS_13ISensorServerEEE(void* server) {
		using WaitFn = int32_t (*)(void*);
		static WaitFn real_wait = reinterpret_cast<WaitFn>(dlsym(
			RTLD_NEXT, "_ZN7android13SensorManager20waitForSensorServiceEPNS_2spINS_13ISensorServerEEE"));
		if (!real_wait || real_wait == &_ZN7android13SensorManager20waitForSensorServiceEPNS_2spINS_13ISensorServerEEE) {
			return -38;
		}
		int32_t err = real_wait(server);
		if (err == 0 && server != nullptr && *reinterpret_cast<void* const*>(server) != nullptr) {
			return 0;
		}
		for (int attempt = 0; attempt < 120; ++attempt) {
			usleep(500000);
			err = real_wait(server);
			if (err == 0 && server != nullptr && *reinterpret_cast<void* const*>(server) != nullptr) {
				return 0;
			}
		}
		return err;
	}

}
