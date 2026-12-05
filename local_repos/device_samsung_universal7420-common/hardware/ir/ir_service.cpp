#define LOG_TAG "ConsumerIrExynos"

#include <aidl/android/hardware/ir/BnConsumerIr.h>
#include <aidl/android/hardware/ir/ConsumerIrFreqRange.h>

#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <android/log.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/lirc.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#ifndef LIRC_SET_SEND_CARRIER
#define LIRC_SET_SEND_CARRIER _IOW('i', 0x00000013, uint32_t)
#endif

#define ALOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define ALOGW(...) __android_log_print(ANDROID_LOG_WARN, LOG_TAG, __VA_ARGS__)
#define ALOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace aidl::android::hardware::ir {

using ::ndk::ScopedAStatus;

namespace {

constexpr const char* kLircDevPath = "/dev/lirc0";
constexpr const char* kIrSendPath = "/sys/class/sensors/irled_remote/irled_send";
constexpr const char* kIrResultPath = "/sys/class/sensors/irled_remote/irled_send_result";
constexpr int32_t kMinFreqHz = 16000;
constexpr int32_t kMaxFreqHz = 60000;
constexpr size_t kMaxPayloadLen = 1020;

int transmitViaLirc(int32_t carrierFreqHz, const std::vector<int32_t>& pattern) {
    int fd = open(kLircDevPath, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return -errno;

    uint32_t carrier = static_cast<uint32_t>(carrierFreqHz);
    if (ioctl(fd, LIRC_SET_SEND_CARRIER, &carrier) < 0 && errno != ENOTTY) {
        ALOGW("LIRC_SET_SEND_CARRIER(%u) failed: %s", carrier, strerror(errno));
    }

    std::vector<uint32_t> txBuf;
    txBuf.reserve(pattern.size());
    for (int32_t us : pattern) {
        txBuf.push_back(static_cast<uint32_t>(us));
    }
    // Linux rc-core lirc_transmit() requires an odd pulse/space count ending on a pulse
    if (txBuf.size() > 1 && (txBuf.size() % 2) == 0) {
        txBuf.pop_back();
    }

    const uint8_t* ptr = reinterpret_cast<const uint8_t*>(txBuf.data());
    size_t left = txBuf.size() * sizeof(uint32_t);
    int err = 0;
    while (left > 0) {
        ssize_t n = write(fd, ptr, left);
        if (n < 0) {
            if (errno == EINTR) continue;
            err = -errno;
            break;
        }
        ptr += n;
        left -= static_cast<size_t>(n);
    }
    close(fd);
    return err;
}

int writeIrPatternSysfs(const std::string& payload) {
    int fd = -1;
    for (int attempt = 0; attempt < 10; ++attempt) {
        fd = open(kIrSendPath, O_WRONLY | O_CLOEXEC);
        if (fd >= 0) break;
        if (errno != EINTR && errno != EAGAIN && errno != EACCES) {
            return -errno;
        }
        sched_yield();
    }
    if (fd < 0) return -errno;

    const char* ptr = payload.data();
    size_t left = payload.size();
    int err = 0;
    while (left > 0) {
        ssize_t n = write(fd, ptr, left);
        if (n < 0) {
            if (errno == EINTR) continue;
            err = -errno;
            break;
        }
        ptr += n;
        left -= static_cast<size_t>(n);
    }
    close(fd);
    return err;
}

int readIrResultSysfs() {
    int fd = open(kIrResultPath, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -errno;
    char buf[16] = {};
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    int saved = errno;
    close(fd);
    if (n <= 0) return n < 0 ? -saved : -EIO;
    return atoi(buf);
}

}  // namespace

class ExynosConsumerIr : public BnConsumerIr {
public:
    ScopedAStatus getCarrierFreqs(std::vector<ConsumerIrFreqRange>* _aidl_return) override {
        if (!_aidl_return) {
            return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }
        if (access(kLircDevPath, F_OK) != 0 && access(kIrSendPath, F_OK) != 0) {
            *_aidl_return = {};
            return ScopedAStatus::ok();
        }
        ConsumerIrFreqRange range{};
        range.minHz = kMinFreqHz;
        range.maxHz = kMaxFreqHz;
        *_aidl_return = {range};
        return ScopedAStatus::ok();
    }

    ScopedAStatus transmit(int32_t in_carrierFreqHz,
                           const std::vector<int32_t>& in_pattern) override {
        if (in_carrierFreqHz < kMinFreqHz || in_carrierFreqHz > kMaxFreqHz) {
            return ScopedAStatus::fromExceptionCode(EX_UNSUPPORTED_OPERATION);
        }
        if (in_pattern.empty()) {
            return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
        }

        uint64_t totalUs = 0;
        for (int32_t us : in_pattern) {
            if (us <= 0) {
                return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
            }
            totalUs += static_cast<uint64_t>(us);
        }

        std::lock_guard<std::mutex> lk(mMutex);
        if (access(kLircDevPath, F_OK) == 0) {
            int rc = transmitViaLirc(in_carrierFreqHz, in_pattern);
            if (rc < 0) {
                ALOGE("transmitViaLirc(%s) failed: %d (%s)", kLircDevPath, rc, strerror(-rc));
                return ScopedAStatus::fromServiceSpecificError(-rc);
            }
            ALOGI("transmit(lirc0) freq=%d entries=%zu us=%llu",
                  in_carrierFreqHz, in_pattern.size(),
                  static_cast<unsigned long long>(totalUs));
            return ScopedAStatus::ok();
        }

        std::string payload = std::to_string(in_carrierFreqHz);
        for (int32_t us : in_pattern) {
            payload.push_back(',');
            payload.append(std::to_string(us));
            if (payload.size() >= kMaxPayloadLen) {
                ALOGE("IR pattern exceeds max payload length (%zu >= %zu)",
                      payload.size(), kMaxPayloadLen);
                return ScopedAStatus::fromExceptionCode(EX_ILLEGAL_ARGUMENT);
            }
        }

        int rc = writeIrPatternSysfs(payload);
        if (rc < 0) {
            ALOGE("writeIrPatternSysfs failed: %d (%s)", rc, strerror(-rc));
            return ScopedAStatus::fromServiceSpecificError(-rc);
        }

        /* Match Samsung HAL timing contract: block for transmit duration */
        if (totalUs > 0 && totalUs < 10000000ULL) {
            usleep(static_cast<useconds_t>(totalUs));
        }
        int res = readIrResultSysfs();
        if (res < 0) {
            ALOGW("irled_send_result read returned %d", res);
        } else {
            ALOGI("transmit(sysfs) freq=%d entries=%zu us=%llu result=%d",
                  in_carrierFreqHz, in_pattern.size(),
                  static_cast<unsigned long long>(totalUs), res);
        }
        return ScopedAStatus::ok();
    }

private:
    std::mutex mMutex;
};

}  // namespace aidl::android::hardware::ir

int main() {
    ALOGI("Starting Exynos7420 AIDL ConsumerIr HAL service (LIRC + sysfs)");
    ABinderProcess_setThreadPoolMaxThreadCount(2);
    auto service = ndk::SharedRefBase::make<aidl::android::hardware::ir::ExynosConsumerIr>();
    const std::string instance =
        std::string(aidl::android::hardware::ir::IConsumerIr::descriptor) + "/default";
    binder_status_t status = AServiceManager_addService(service->asBinder().get(), instance.c_str());
    if (status != STATUS_OK) {
        ALOGE("AServiceManager_addService(%s) failed: %d", instance.c_str(), status);
        return 1;
    }
    ALOGI("Registered %s successfully", instance.c_str());
    ABinderProcess_joinThreadPool();
    return 0;
}
