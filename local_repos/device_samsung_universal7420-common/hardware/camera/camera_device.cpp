#define LOG_TAG "s6cam_device"
#include "camera_device.h"

#include <aidl/android/hardware/camera/common/Status.h>
#include <aidl/android/hardware/camera/device/BufferStatus.h>
#include <aidl/android/hardware/camera/device/CaptureResult.h>
#include <aidl/android/hardware/camera/device/ErrorCode.h>
#include <aidl/android/hardware/camera/device/ErrorMsg.h>
#include <aidl/android/hardware/camera/device/NotifyMsg.h>
#include <aidl/android/hardware/camera/device/ShutterMsg.h>
#include <aidl/android/hardware/camera/device/StreamType.h>
#include <aidl/android/hardware/graphics/common/BufferUsage.h>
#include <aidl/android/hardware/graphics/common/Dataspace.h>
#include <aidl/android/hardware/graphics/common/PixelFormat.h>
#include <dirent.h>
#include <fcntl.h>
#include <hardware/gralloc.h>
#include <linux/videodev2.h>
#include <log/log.h>
#include <poll.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace s6cam {

namespace {

using CamStatus = ::aidl::android::hardware::camera::common::Status;
using ::aidl::android::hardware::camera::device::BufferStatus;
using ::aidl::android::hardware::camera::device::ErrorCode;
using ::aidl::android::hardware::camera::device::ErrorMsg;
using ::aidl::android::hardware::camera::device::NotifyMsg;
using ::aidl::android::hardware::camera::device::ShutterMsg;
using ::aidl::android::hardware::camera::device::StreamType;
using ::aidl::android::hardware::graphics::common::BufferUsage;
using ::aidl::android::hardware::graphics::common::Dataspace;
using ::aidl::android::hardware::graphics::common::PixelFormat;

ScopedAStatus serviceErr(CamStatus s, const char* msg = "") {
    return ScopedAStatus::fromServiceSpecificErrorWithMessage(static_cast<int32_t>(s), msg);
}

int64_t monotonicNowNs() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

bool writeSysfs(const char* path, const char* val) {
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    ssize_t n = write(fd, val, std::strlen(val));
    int err = errno;
    close(fd);
    if (n < 0) {
        ALOGW("writeSysfs(%s, %s) failed: %s", path, val, strerror(err));
        return false;
    }
    return true;
}

bool readSysfsInt(const char* path, int* outVal) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return false;
    char buf[32] = {};
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return false;
    *outVal = std::atoi(buf);
    return true;
}

bool findFlashLedSysfs(std::string* outBrightPath, int* outMaxBright) {
    static std::mutex mtx;
    static bool cached = false;
    static std::string cachedBright;
    static int cachedMax = 15;

    std::lock_guard<std::mutex> lk(mtx);
    if (cached && access(cachedBright.c_str(), F_OK) == 0) {
        if (outBrightPath) *outBrightPath = cachedBright;
        if (outMaxBright) *outMaxBright = cachedMax;
        return true;
    }

    DIR* dir = opendir("/sys/class/leds");
    if (!dir) return false;
    struct dirent* ent = nullptr;
    while ((ent = readdir(dir)) != nullptr) {
        if (ent->d_name[0] == '.') continue;
        std::string name(ent->d_name);
        if (name.find("flash") == std::string::npos && name.find("torch") == std::string::npos) {
            continue;
        }
        std::string base = "/sys/class/leds/" + name;
        std::string bPath = base + "/brightness";
        if (access(bPath.c_str(), F_OK) == 0) {
            int maxB = 15;
            (void)readSysfsInt((base + "/max_brightness").c_str(), &maxB);
            if (maxB < 1) maxB = 15;
            cached = true;
            cachedBright = bPath;
            cachedMax = maxB;
            closedir(dir);
            if (outBrightPath) *outBrightPath = cachedBright;
            if (outMaxBright) *outMaxBright = cachedMax;
            return true;
        }
    }
    closedir(dir);
    return false;
}

bool hasTorchSysfs() {
    if (access("/sys/class/camera/flash/rear_torch_flash", F_OK) == 0) return true;
    return findFlashLedSysfs(nullptr, nullptr);
}

bool setTorchSysfs(bool on, int32_t level = 6) {
    if (access("/sys/class/camera/flash/rear_torch_flash", F_OK) == 0) {
        if (!on) {
            bool ok = writeSysfs("/sys/class/camera/flash/rear_torch_flash", "0");
            (void)writeSysfs("/sys/class/camera/flash/rear_flash", "0");
            return ok;
        }
        int clamped = std::clamp(level, 1, 15);
        int val = (clamped == 1) ? 1001 : clamped;
        char buf[16];
        std::snprintf(buf, sizeof(buf), "%d", val);
        return writeSysfs("/sys/class/camera/flash/rear_torch_flash", buf);
    }

    std::string ledBright;
    int maxB = 15;
    if (!findFlashLedSysfs(&ledBright, &maxB)) {
        return false;
    }
    if (!on) {
        return writeSysfs(ledBright.c_str(), "0");
    }
    int clamped = std::clamp(level, 1, 15);
    int scaled = std::clamp<int>(static_cast<int>(std::lround((clamped / 15.0) * maxB)), 1, maxB);
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%d", scaled);
    return writeSysfs(ledBright.c_str(), buf);
}

bool isValidStreamConfig(const CameraStaticConfig& cfg, const StreamConfiguration& sc) {
    if (sc.streams.empty()) return false;
    int blobCount = 0;
    for (const auto& s : sc.streams) {
        if (s.streamType != StreamType::OUTPUT) return false;
        if (s.width <= 0 || s.height <= 0 || s.width > cfg.activeWidth || s.height > cfg.activeHeight) {
            // Note: BLOB width/height matches image size in ConfigureStreams
            return false;
        }
        if (s.format == PixelFormat::BLOB) {
            if (++blobCount > 1) return false;
        } else if (s.format != PixelFormat::IMPLEMENTATION_DEFINED &&
                   s.format != PixelFormat::YCBCR_420_888 &&
                   s.format != PixelFormat::YV12 &&
                   s.format != PixelFormat::YCRCB_420_SP &&
                   s.format != PixelFormat::RGBA_8888 &&
                   s.format != PixelFormat::RGBX_8888) {
            return false;
        }
    }
    return true;
}

}  // namespace

AidlCameraDeviceSession::AidlCameraDeviceSession(const V4l2DeviceNodes& nodes,
                                                 const CameraStaticConfig& staticCfg,
                                                 std::shared_ptr<ICameraDeviceCallback> callback,
                                                 std::function<void()> onCloseCb)
    : nodes_(nodes),
      staticCfg_(staticCfg),
      callback_(std::move(callback)),
      onCloseCb_(std::move(onCloseCb)),
      pipeline_(nodes),
      aeAwb_(nodes.pattern, nodes.isFront) {}

AidlCameraDeviceSession::~AidlCameraDeviceSession() {
    close();
}

bool AidlCameraDeviceSession::initialize() {
    if (!gralloc_.init()) {
        ALOGE("Failed to initialize GrallocBridge");
        return false;
    }
    if (!pipeline_.openNodes()) {
        ALOGE("Failed to open V4L2 nodes for camera %d", nodes_.cameraId);
        return false;
    }

    if (nodes_.hasHwIsp) {
        af_.enabled = staticCfg_.hasAutofocus;
        af_.afState = ANDROID_CONTROL_AF_STATE_INACTIVE;
        ALOGI("Camera %d initialized in Hardware FIMC-IS ISP mode (max=%dx%d, af=%d)",
              nodes_.cameraId, nodes_.ispMaxWidth, nodes_.ispMaxHeight, af_.enabled ? 1 : 0);
    } else if (staticCfg_.hasAutofocus && pipeline_.getFocusRange(&af_.lensMin, &af_.lensMax)) {
        af_.enabled = true;
        af_.curPos = std::clamp(180, af_.lensMin, af_.lensMax);
        af_.bestPos = af_.curPos;
        af_.afState = ANDROID_CONTROL_AF_STATE_INACTIVE;
        pipeline_.setFocusPos(af_.curPos);
        ALOGI("Camera %d SoftAF initialized (range=%d..%d, initial=%d)",
              nodes_.cameraId, af_.lensMin, af_.lensMax, af_.curPos);
    }

    char memfdProp[PROP_VALUE_MAX] = {};
    if (__system_property_get("sys.use_memfd", memfdProp) > 0 && memfdProp[0] == '1') {
        constexpr size_t kFmqSize = 1024 * 1024;
        requestQueue_ = std::make_unique<MetadataQueue>(kFmqSize, false);
        resultQueue_ = std::make_unique<MetadataQueue>(kFmqSize, false);
        if (!requestQueue_->isValid() || !resultQueue_->isValid()) {
            ALOGI("Using inline metadata transport (FMQ unavailable)");
            requestQueue_.reset();
            resultQueue_.reset();
        }
    } else {
        ALOGI("Using inline metadata transport (sys.use_memfd disabled)");
    }

    stopWorker_ = false;
    workerThread_ = std::thread(&AidlCameraDeviceSession::workerLoop, this);
    ALOGI("Camera %d session opened", nodes_.cameraId);
    return true;
}

ScopedAStatus AidlCameraDeviceSession::close() {
    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        if (closed_) return ScopedAStatus::ok();
        closed_ = true;
    }

    flushing_.store(true);
    {
        std::lock_guard<std::mutex> lk(reqMutex_);
        stopWorker_ = true;
    }
    reqCv_.notify_all();
    if (workerThread_.joinable()) {
        workerThread_.join();
    }

    if (staticCfg_.hasFlash && flashTorchActive_) {
        setTorchSysfs(false);
        flashTorchActive_ = false;
    }

    pipeline_.closeNodes();
    isp_.releaseScratchBuffers();
    gralloc_.clearAll();

    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        activeStreams_.clear();
        lastSettingsBytes_.clear();
    }
    if (onCloseCb_) {
        onCloseCb_();
    }
    ALOGI("Camera %d session closed", nodes_.cameraId);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::configureStreams(const StreamConfiguration& in_reqCfg,
                                                      std::vector<HalStream>* _aidl_return) {
    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        if (closed_) return serviceErr(CamStatus::INTERNAL_ERROR, "Session closed");
    }
    if (!isValidStreamConfig(staticCfg_, in_reqCfg)) {
        return serviceErr(CamStatus::ILLEGAL_ARGUMENT, "Unsupported stream configuration");
    }

    // Wait for any pending requests to drain before resetting active streams
    {
        std::unique_lock<std::mutex> lk(reqMutex_);
        idleCv_.wait(lk, [&]() { return reqDeque_.empty() && !busyWorker_; });
    }

    std::unordered_map<int32_t, ActiveStream> newStreams;
    std::vector<HalStream> halStreams;
    halStreams.reserve(in_reqCfg.streams.size());

    for (const auto& s : in_reqCfg.streams) {
        HalStream hs{};
        hs.id = s.id;
        hs.consumerUsage = BufferUsage(0);
        hs.producerUsage = BufferUsage::CPU_WRITE_OFTEN;
        hs.overrideDataSpace = s.dataSpace;
        hs.physicalCameraId = "";

        if (s.format == PixelFormat::IMPLEMENTATION_DEFINED) {
            const int64_t u = static_cast<int64_t>(s.usage);
            const bool wantYuv =
                (u & static_cast<int64_t>(BufferUsage::VIDEO_ENCODER)) != 0 ||
                (u & static_cast<int64_t>(BufferUsage::CPU_READ_MASK)) != 0;
            hs.overrideFormat = wantYuv ? PixelFormat::YCBCR_420_888 : PixelFormat::RGBA_8888;
            hs.maxBuffers = 4;
        } else {
            hs.overrideFormat = s.format;
            hs.maxBuffers = (s.format == PixelFormat::BLOB) ? 2 : 4;
        }

        ActiveStream as{};
        as.id = s.id;
        as.width = s.width;
        as.height = s.height;
        as.format = static_cast<int32_t>(hs.overrideFormat);
        newStreams.emplace(s.id, as);
        halStreams.push_back(hs);

        ALOGI("configureStreams cam%d: id=%d %dx%d reqFmt=0x%x -> halFmt=0x%x maxBuf=%d",
              nodes_.cameraId, s.id, s.width, s.height,
              static_cast<int32_t>(s.format), as.format, hs.maxBuffers);
    }

    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        for (const auto& kv : activeStreams_) {
            if (newStreams.find(kv.first) == newStreams.end()) {
                gralloc_.removeStream(kv.first);
            }
        }
        activeStreams_ = std::move(newStreams);
        lastSettingsBytes_.clear();
    }

    // Pre-start V4L2 stream immediately for minimal shutter latency
    if (nodes_.hasHwIsp) {
        int32_t maxW = 0;
        int32_t maxH = 0;
        bool allFourThree = true;
        bool anyWide = false;
        for (const auto& s : in_reqCfg.streams) {
            maxW = std::max(maxW, s.width);
            maxH = std::max(maxH, s.height);
            if (s.width * 10 > s.height * 14) allFourThree = false;
            if (s.width * 10 > s.height * 15) anyWide = true;
        }
        int32_t targetW = std::min(1920, nodes_.ispMaxWidth);
        int32_t targetH = std::min(1080, nodes_.ispMaxHeight);
        if (nodes_.isFront) {
            if (!anyWide || maxW <= 1440) {
                targetW = std::min(1440, nodes_.ispMaxWidth);
                targetH = std::min(1080, nodes_.ispMaxHeight);
            }
        } else {
            if (allFourThree && maxW <= 1440 && maxH <= 1080) {
                targetW = std::min(1440, nodes_.ispMaxWidth);
                targetH = std::min(1080, nodes_.ispMaxHeight);
            } else if (maxW > targetW || maxH > targetH) {
                targetW = std::min(maxW, nodes_.ispMaxWidth);
                targetH = std::min(maxH, nodes_.ispMaxHeight);
            }
        }
        targetW = std::clamp(targetW, 352, nodes_.ispMaxWidth) & ~15;
        targetH = std::clamp(targetH, 192, nodes_.ispMaxHeight) & ~1;
        ispStreamW_ = targetW;
        ispStreamH_ = targetH;
        if (!pipeline_.startStream(ispStreamW_, ispStreamH_, 4)) {
            ALOGW("HW ISP stream %dx%d failed, falling back to 1280x720", ispStreamW_, ispStreamH_);
            ispStreamW_ = 1280;
            ispStreamH_ = 720;
            if (!pipeline_.startStream(ispStreamW_, ispStreamH_, 4)) {
                return serviceErr(CamStatus::INTERNAL_ERROR, "Failed to start HW ISP stream");
            }
        }
    } else {
        if (!pipeline_.startStream(nodes_.previewWidth, nodes_.previewHeight, 3)) {
            return serviceErr(CamStatus::INTERNAL_ERROR, "Failed to start V4L2 viewfinder stream");
        }
        sensorLimits_ = pipeline_.querySensorLimits();
        aeAwb_.reset(sensorLimits_);
    }

    *_aidl_return = std::move(halStreams);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::constructDefaultRequestSettings(
    RequestTemplate in_type, AidlCameraMetadata* _aidl_return) {
    std::lock_guard<std::mutex> lk(stateMutex_);
    if (closed_) return serviceErr(CamStatus::INTERNAL_ERROR, "Session closed");
    *_aidl_return = buildDefaultRequest(staticCfg_, in_type);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::flush() {
    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        if (closed_) return serviceErr(CamStatus::INTERNAL_ERROR, "Session closed");
    }

    flushing_.store(true);
    {
        std::unique_lock<std::mutex> lk(reqMutex_);
        idleCv_.wait(lk, [&]() { return reqDeque_.empty() && !busyWorker_; });
    }
    flushing_.store(false);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::getCaptureRequestMetadataQueue(
    MQDescriptor<int8_t, SynchronizedReadWrite>* _aidl_return) {
    if (requestQueue_ && requestQueue_->isValid()) {
        *_aidl_return = requestQueue_->dupeDesc();
    }
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::getCaptureResultMetadataQueue(
    MQDescriptor<int8_t, SynchronizedReadWrite>* _aidl_return) {
    if (resultQueue_ && resultQueue_->isValid()) {
        *_aidl_return = resultQueue_->dupeDesc();
    }
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::isReconfigurationRequired(
    const AidlCameraMetadata& /*in_old*/, const AidlCameraMetadata& /*in_new*/, bool* _aidl_return) {
    *_aidl_return = false;
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::processCaptureRequest(
    const std::vector<CaptureRequest>& in_requests,
    const std::vector<BufferCache>& in_cachesToRemove,
    int32_t* _aidl_return) {
    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        if (closed_) return serviceErr(CamStatus::INTERNAL_ERROR, "Session closed");
    }

    for (const auto& rm : in_cachesToRemove) {
        gralloc_.removeCached(rm.streamId, rm.bufferId);
    }

    int32_t accepted = 0;
    for (const auto& req : in_requests) {
        QueuedReq q{};
        q.frameNumber = req.frameNumber;

        if (req.fmqSettingsSize > 0 && requestQueue_ && requestQueue_->isValid()) {
            q.settingsBytes.resize(static_cast<size_t>(req.fmqSettingsSize));
            if (!requestQueue_->read(reinterpret_cast<int8_t*>(q.settingsBytes.data()),
                                     q.settingsBytes.size())) {
                ALOGE("Failed reading %lld bytes from request FMQ",
                      static_cast<long long>(req.fmqSettingsSize));
                q.settingsBytes.clear();
            }
        } else if (!req.settings.metadata.empty()) {
            q.settingsBytes = req.settings.metadata;
        }

        {
            std::lock_guard<std::mutex> lk(stateMutex_);
            if (q.settingsBytes.empty()) {
                q.settingsBytes = lastSettingsBytes_;
            } else {
                lastSettingsBytes_ = q.settingsBytes;
            }
        }

        for (const auto& ob : req.outputBuffers) {
            native_handle_t* hnd = gralloc_.getOrImportLocked(ob.streamId, ob.bufferId, ob.buffer);
            int fenceFd = -1;
            if (!ob.acquireFence.fds.empty() && ob.acquireFence.fds[0].get() >= 0) {
                fenceFd = fcntl(ob.acquireFence.fds[0].get(), F_DUPFD_CLOEXEC, 0);
            }
            q.outputs.push_back(QueuedBuf{ob.streamId, ob.bufferId, hnd, fenceFd});
        }

        {
            std::lock_guard<std::mutex> lk(reqMutex_);
            reqDeque_.push_back(std::move(q));
        }
        reqCv_.notify_one();
        ++accepted;
    }

    *_aidl_return = accepted;
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::signalStreamFlush(const std::vector<int32_t>& /*ids*/,
                                                         int32_t /*counter*/) {
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::switchToOffline(
    const std::vector<int32_t>& /*keep*/, CameraOfflineSessionInfo* /*info*/,
    std::shared_ptr<ICameraOfflineSession>* _aidl_return) {
    *_aidl_return = nullptr;
    return serviceErr(CamStatus::OPERATION_NOT_SUPPORTED, "Offline session not supported");
}

ScopedAStatus AidlCameraDeviceSession::repeatingRequestEnd(int32_t /*frame*/,
                                                           const std::vector<int32_t>& /*ids*/) {
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDeviceSession::configureStreamsV2(const StreamConfiguration& /*cfg*/,
                                                          ConfigureStreamsRet* /*ret*/) {
    return serviceErr(CamStatus::OPERATION_NOT_SUPPORTED, "Use configureStreams");
}

void AidlCameraDeviceSession::workerLoop() {
    while (true) {
        QueuedReq req;
        {
            std::unique_lock<std::mutex> lk(reqMutex_);
            reqCv_.wait(lk, [&]() { return stopWorker_ || !reqDeque_.empty(); });
            if (stopWorker_ && reqDeque_.empty()) {
                busyWorker_ = false;
                idleCv_.notify_all();
                return;
            }
            req = std::move(reqDeque_.front());
            reqDeque_.pop_front();
            busyWorker_ = true;
        }

        const bool errFlush = stopWorker_ || flushing_.load();
        if (errFlush) {
            returnQueuedAsError(req);
        } else {
            processSingleRequest(req, false);
        }

        {
            std::lock_guard<std::mutex> lk(reqMutex_);
            busyWorker_ = false;
            if (reqDeque_.empty()) {
                idleCv_.notify_all();
            }
        }
    }
}

void AidlCameraDeviceSession::returnQueuedAsError(const QueuedReq& req) {
    for (const auto& qb : req.outputs) {
        if (qb.acquireFenceFd >= 0) ::close(qb.acquireFenceFd);
    }

    if (callback_) {
        ErrorMsg em{};
        em.frameNumber = req.frameNumber;
        em.errorStreamId = -1;
        em.errorCode = ErrorCode::ERROR_REQUEST;
        NotifyMsg nm;
        nm.set<NotifyMsg::Tag::error>(em);
        std::lock_guard<std::mutex> cbLk(callbackMutex_);
        callback_->notify({nm});

        CaptureResult res{};
        res.frameNumber = req.frameNumber;
        res.fmqResultSize = 0;
        res.partialResult = 0;
        res.inputBuffer.streamId = -1;
        for (const auto& qb : req.outputs) {
            StreamBuffer sb{};
            sb.streamId = qb.streamId;
            sb.bufferId = qb.bufferId;
            sb.status = BufferStatus::ERROR;
            res.outputBuffers.push_back(std::move(sb));
        }
        std::vector<CaptureResult> results;
        results.push_back(std::move(res));
        callback_->processCaptureResult(results);
    }
}

void AidlCameraDeviceSession::processSingleRequest(const QueuedReq& req, bool /*isErrorFlush*/) {
    IspRequestParams params = parseRequestParams(req.settingsBytes);
    params.focalLengthMm = staticCfg_.focalLengthMm;

    // Wait on buffer acquire fences before writing
    for (const auto& qb : req.outputs) {
        if (qb.acquireFenceFd >= 0) {
            struct pollfd pfd{};
            pfd.fd = qb.acquireFenceFd;
            pfd.events = POLLIN;
            poll(&pfd, 1, 1500);
            ::close(qb.acquireFenceFd);
        }
    }

    // Check configured streams for this request (JPEG BLOB vs preview/video)
    bool needFullMode = false;
    bool hasBlob = false;
    std::vector<ActiveStream> targetStreams(req.outputs.size());
    {
        std::lock_guard<std::mutex> lk(stateMutex_);
        for (size_t i = 0; i < req.outputs.size(); ++i) {
            auto it = activeStreams_.find(req.outputs[i].streamId);
            if (it != activeStreams_.end()) {
                targetStreams[i] = it->second;
                if (it->second.format == HAL_PIXEL_FORMAT_BLOB) {
                    hasBlob = true;
                }
                if (!nodes_.hasHwIsp &&
                    (it->second.width > nodes_.previewWidth ||
                     it->second.height > nodes_.previewHeight)) {
                    needFullMode = true;
                }
            }
        }
    }

    // Hardware FIMC-IS ISP streams full NV12 continuously at 30fps with zero mode-switch delay!
    const bool switchedToFull =
        !nodes_.hasHwIsp && needFullMode &&
        (nodes_.fullWidth > nodes_.previewWidth || nodes_.fullHeight > nodes_.previewHeight);

    if (nodes_.hasHwIsp) {
        if (!pipeline_.isStreaming()) {
            pipeline_.startStream(ispStreamW_, ispStreamH_, 4);
        }
        pipeline_.applyIspControls(params, staticCfg_.hasAutofocus);

        bool captureFlashFired = false;
        if (staticCfg_.hasFlash) {
            const bool wantTorch = (params.flashMode == ANDROID_FLASH_MODE_TORCH);
            const bool wantCaptureStrobe =
                (hasBlob && !wantTorch) &&
                (params.flashMode == ANDROID_FLASH_MODE_SINGLE ||
                 params.aeMode == ANDROID_CONTROL_AE_MODE_ON_ALWAYS_FLASH ||
                 (params.aeMode == ANDROID_CONTROL_AE_MODE_ON_AUTO_FLASH &&
                  lastHwExposureNs_ >= 22000000LL));

            if (wantCaptureStrobe) {
                setTorchSysfs(true, 12);
                flashTorchActive_ = true;
                captureFlashFired = true;
                // Drain 2 frames (~66ms) so HW FIMC-IS A5 AE adapts cleanly under flash assist
                for (int k = 0; k < 2 && !flushing_.load() && !stopWorker_; ++k) {
                    RawFrameView skip{};
                    if (pipeline_.dequeueFrame(&skip, 250, false)) {
                        pipeline_.requeueFrame(skip.bufferIndex);
                    }
                }
            } else if (wantTorch != flashTorchActive_) {
                setTorchSysfs(wantTorch, 4);
                flashTorchActive_ = wantTorch;
            }
        }

        const int64_t t0Ns = monotonicNowNs();
        RawFrameView frame{};
        const bool dropStale = !hasBlob;
        bool gotFrame = pipeline_.dequeueFrame(&frame, 2000, dropStale);
        const int64_t tDeqDoneNs = monotonicNowNs();
        int64_t tsNs = (gotFrame && frame.timestampNs > 0) ? frame.timestampNs : tDeqDoneNs;

        if (captureFlashFired) {
            if (params.flashMode == ANDROID_FLASH_MODE_TORCH) {
                setTorchSysfs(true, 4);
                flashTorchActive_ = true;
            } else {
                setTorchSysfs(false);
                flashTorchActive_ = false;
            }
        }
        if (!staticCfg_.hasFlash) {
            lastFlashState_ = ANDROID_FLASH_STATE_UNAVAILABLE;
        } else if (captureFlashFired || flashTorchActive_) {
            lastFlashState_ = ANDROID_FLASH_STATE_FIRED;
        } else {
            lastFlashState_ = ANDROID_FLASH_STATE_READY;
        }

        const int64_t tStageStartNs = monotonicNowNs();
        const uint8_t* stagedYuv = nullptr;
        int32_t frameW = frame.width;
        int32_t frameH = frame.height;
        bool isNv21 = (frame.pixFmt == V4L2_PIX_FMT_NV21);
        if (gotFrame && frame.isYuv && frame.yuvData) {
            stagedYuv = isp_.stageNv12(frame.yuvData, frame.width, frame.height, frame.strideBytes);
            pipeline_.requeueFrame(frame.bufferIndex);
            if (!stagedYuv) gotFrame = false;
        } else if (gotFrame) {
            pipeline_.requeueFrame(frame.bufferIndex);
            gotFrame = false;
        }
        const int64_t tStageDoneNs = monotonicNowNs();

        AeAwbResult hwMeta{};
        hwMeta.isFront = nodes_.isFront;
        hwMeta.appliedExposureNs = lastHwExposureNs_;
        hwMeta.appliedSensitivity = lastHwIso_;
        hwMeta.aeState = params.aeLock ? ANDROID_CONTROL_AE_STATE_LOCKED
                                       : ANDROID_CONTROL_AE_STATE_CONVERGED;
        hwMeta.awbState = params.awbLock ? ANDROID_CONTROL_AWB_STATE_LOCKED
                                         : ANDROID_CONTROL_AWB_STATE_CONVERGED;

        IspTelemetry tel{};
        if (pipeline_.readIspTelemetry(&tel)) {
            if (tel.exposureNs > 0) {
                lastHwExposureNs_ = tel.exposureNs;
                hwMeta.appliedExposureNs = tel.exposureNs;
            }
            if (tel.iso > 0) {
                lastHwIso_ = tel.iso;
                hwMeta.appliedSensitivity = tel.iso;
            }
        }

        if (staticCfg_.hasAutofocus) {
            const bool isCaf = (params.afMode == ANDROID_CONTROL_AF_MODE_CONTINUOUS_PICTURE ||
                                params.afMode == ANDROID_CONTROL_AF_MODE_CONTINUOUS_VIDEO);
            if (params.afTrigger == ANDROID_CONTROL_AF_TRIGGER_START) {
                af_.activeTrigger = true;
            } else if (params.afTrigger == ANDROID_CONTROL_AF_TRIGGER_CANCEL) {
                af_.activeTrigger = false;
            }
            if (params.afMode == ANDROID_CONTROL_AF_MODE_OFF) {
                af_.moving = false;
                af_.activeTrigger = false;
                af_.afState = ANDROID_CONTROL_AF_STATE_INACTIVE;
            } else if (tel.valid && (tel.afStatus & V4L2_AUTO_FOCUS_STATUS_BUSY)) {
                af_.moving = true;
                af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_ACTIVE_SCAN
                                                : (isCaf ? ANDROID_CONTROL_AF_STATE_PASSIVE_SCAN
                                                         : ANDROID_CONTROL_AF_STATE_ACTIVE_SCAN);
            } else if (tel.valid && (tel.afStatus & V4L2_AUTO_FOCUS_STATUS_FAILED)) {
                af_.moving = false;
                af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_NOT_FOCUSED_LOCKED
                                                : (isCaf ? ANDROID_CONTROL_AF_STATE_PASSIVE_UNFOCUSED
                                                         : ANDROID_CONTROL_AF_STATE_NOT_FOCUSED_LOCKED);
            } else {
                af_.moving = false;
                af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_FOCUSED_LOCKED
                                                : (isCaf ? ANDROID_CONTROL_AF_STATE_PASSIVE_FOCUSED
                                                         : ANDROID_CONTROL_AF_STATE_FOCUSED_LOCKED);
            }
        }

        if (callback_) {
            ShutterMsg sm{};
            sm.frameNumber = req.frameNumber;
            sm.timestamp = tsNs;
            sm.readoutTimestamp = tsNs + 10000000LL;
            NotifyMsg nm;
            nm.set<NotifyMsg::Tag::shutter>(sm);
            callback_->notify({nm});
        }

        std::vector<StreamBuffer> outBuffers;
        outBuffers.reserve(req.outputs.size());
        for (size_t i = 0; i < req.outputs.size(); ++i) {
            const auto& qb = req.outputs[i];
            const auto& st = targetStreams[i];
            StreamBuffer sb{};
            sb.streamId = qb.streamId;
            sb.bufferId = qb.bufferId;
            sb.status = BufferStatus::ERROR;

            LockedOutput lo{};
            if (gotFrame && stagedYuv && qb.handle && st.id >= 0 &&
                gralloc_.lockForWrite(qb.handle, st.width, st.height, st.format, &lo)) {
                int32_t blobBytes = 0;
                bool ok = isp_.processNv12Output(stagedYuv, frameW, frameH, isNv21,
                                                 staticCfg_.activeWidth, staticCfg_.activeHeight,
                                                 hwMeta, params, lo, &blobBytes);
                gralloc_.unlock(qb.handle);
                if (ok) sb.status = BufferStatus::OK;
            }
            outBuffers.push_back(std::move(sb));
        }

        const int64_t tIspDoneNs = monotonicNowNs();
        if (!hasBlob && gotFrame) {
            if (perfWindowStartNs_ == 0) perfWindowStartNs_ = t0Ns;
            perfDeqSumNs_ += (tDeqDoneNs - t0Ns);
            perfStageSumNs_ += (tStageDoneNs - tStageStartNs);
            perfIspSumNs_ += (tIspDoneNs - tStageDoneNs);
            if (++perfFrames_ >= 90) {
                double winSec = std::max(1e-3, static_cast<double>(tIspDoneNs - perfWindowStartNs_) / 1e9);
                ALOGI("cam%d HW-ISP perf: %u frames in %.2fs (%.1f fps) avg deq=%.1fms stage=%.1fms out=%.1fms exp=%.1fms iso=%d afState=%u",
                      nodes_.cameraId, perfFrames_, winSec, perfFrames_ / winSec,
                      (perfDeqSumNs_ / 1e6) / perfFrames_,
                      (perfStageSumNs_ / 1e6) / perfFrames_,
                      (perfIspSumNs_ / 1e6) / perfFrames_,
                      hwMeta.appliedExposureNs / 1e6, hwMeta.appliedSensitivity,
                      static_cast<unsigned>(af_.afState));
                perfFrames_ = 0;
                perfWindowStartNs_ = tIspDoneNs;
                perfDeqSumNs_ = 0;
                perfStageSumNs_ = 0;
                perfIspSumNs_ = 0;
            }
        }

        if (callback_) {
            AidlCameraMetadata resultMeta = buildResultMetadata(params, hwMeta, tsNs);
            CaptureResult cr{};
            cr.frameNumber = req.frameNumber;
            cr.partialResult = 1;
            cr.inputBuffer.streamId = -1;
            cr.outputBuffers = std::move(outBuffers);

            bool wroteFmq = false;
            if (resultQueue_ && resultQueue_->isValid() && !resultMeta.metadata.empty()) {
                std::lock_guard<std::mutex> fmqLk(resultQueueMutex_);
                if (resultQueue_->availableToWrite() >= resultMeta.metadata.size()) {
                    if (resultQueue_->write(reinterpret_cast<const int8_t*>(resultMeta.metadata.data()),
                                            resultMeta.metadata.size())) {
                        cr.fmqResultSize = static_cast<int64_t>(resultMeta.metadata.size());
                        wroteFmq = true;
                    }
                }
            }
            if (!wroteFmq) {
                cr.fmqResultSize = 0;
                cr.result = std::move(resultMeta);
            }

            std::vector<CaptureResult> results;
            results.push_back(std::move(cr));
            std::lock_guard<std::mutex> cbLk(callbackMutex_);
            callback_->processCaptureResult(results);
        }
        return;
    }

    bool captureFlashFired = false;
    bool hasFlashAe = false;
    AeAwbResult flashAeRes{};
    if (staticCfg_.hasFlash) {
        const AeAwbResult curAe = aeAwb_.current();
        const bool wantTorch = (params.flashMode == ANDROID_FLASH_MODE_TORCH);
        const bool wantCaptureStrobe =
            (switchedToFull && !wantTorch) &&
            (params.flashMode == ANDROID_FLASH_MODE_SINGLE ||
             params.aeMode == ANDROID_CONTROL_AE_MODE_ON_ALWAYS_FLASH ||
             (params.aeMode == ANDROID_CONTROL_AE_MODE_ON_AUTO_FLASH &&
              curAe.appliedExposureNs >= 22000000LL));

        if (wantCaptureStrobe) {
            if (!pipeline_.isStreaming()) {
                pipeline_.startStream(nodes_.previewWidth, nodes_.previewHeight, 3);
                sensorLimits_ = pipeline_.querySensorLimits();
                aeAwb_.reset(sensorLimits_);
                pipeline_.applyExposureGain(sensorLimits_.expoDef, sensorLimits_.againDef,
                                            sensorLimits_.dgainDef);
            }
            setTorchSysfs(true, 12);  // 240 mA continuous assist avoids rolling-shutter flash banding
            flashTorchActive_ = true;
            captureFlashFired = true;

            // Drain pre-torch queued frames, then meter twice with fast damping (~230ms total)
            // so full-res capture converges accurately under flash illumination.
            AeAwbController flashAe = aeAwb_;
            for (int k = 0; k < 7 && !flushing_.load() && !stopWorker_; ++k) {
                RawFrameView mframe{};
                if (pipeline_.dequeueFrame(&mframe, 400)) {
                    const uint16_t* staged = (k == 2 || k == 5)
                        ? isp_.stageRaw(mframe.data, mframe.width, mframe.height, mframe.strideBytes)
                        : nullptr;
                    pipeline_.requeueFrame(mframe.bufferIndex);
                    if (staged) {
                        flashAeRes = flashAe.updateFromRaw(staged, mframe.width, mframe.height,
                                                           isp_.stagedStrideBytes(), params, true);
                        pipeline_.applyExposureGain(flashAeRes.exposureLines, flashAeRes.analogGain,
                                                    flashAeRes.digitalGain);
                        hasFlashAe = true;
                    }
                }
            }
        } else if (wantTorch != flashTorchActive_) {
            setTorchSysfs(wantTorch, 4);
            flashTorchActive_ = wantTorch;
        }
    }

    if (switchedToFull && af_.enabled && af_.scanning) {
        const bool moved = (af_.curPos != af_.bestPos);
        pipeline_.setFocusPos(af_.bestPos);
        af_.curPos = af_.bestPos;
        af_.scanning = false;
        af_.moving = false;
        af_.locked = af_.activeTrigger;
        af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_FOCUSED_LOCKED
                                        : ANDROID_CONTROL_AF_STATE_PASSIVE_FOCUSED;
        if (moved) {
            usleep(65000);
        }
    }

    if (switchedToFull && (flushing_.load() || stopWorker_)) {
        if (captureFlashFired || flashTorchActive_) {
            setTorchSysfs(false);
            flashTorchActive_ = false;
        }
        returnQueuedAsError(req);
        return;
    }

    AeAwbResult fullCaptureAe = hasFlashAe ? flashAeRes : aeAwb_.current();
    if (switchedToFull) {
        // Carry over AE gain/exposure into 16MP, compensating for rear mode-0 1.70x sensitivity & 1.12x B/G
        AeAwbResult prevAe = fullCaptureAe;
        if (pipeline_.startStream(nodes_.fullWidth, nodes_.fullHeight, 2)) {
            SensorCtrlLimits fullLim = pipeline_.querySensorLimits();
            double prevLines = prevAe.appliedExposureNs / std::max(1.0, fullLim.lineDurationNs);
            double prevEv = std::max(1.0, prevLines) * (prevAe.analogGain / 32.0) *
                            (prevAe.digitalGain / 256.0) * std::clamp<double>(prevAe.swDgain, 1.0, 8.0);
            double fullEv = (nodes_.isFront || hasFlashAe) ? prevEv : (prevEv / 1.70);
            double lines = std::clamp(fullEv, static_cast<double>(fullLim.expoMin),
                                      static_cast<double>(fullLim.expoMax));
            double rem = fullEv / std::max(1.0, lines);
            double againF = std::clamp(rem * 32.0, static_cast<double>(fullLim.againMin),
                                       static_cast<double>(fullLim.againMax));
            double dgainCap = std::clamp<double>(768.0, fullLim.dgainMin, fullLim.dgainMax);
            double dgainF = std::clamp((fullEv / std::max(1.0, lines * (againF / 32.0))) * 256.0,
                                       static_cast<double>(fullLim.dgainMin), dgainCap);
            int32_t fullExpo = static_cast<int32_t>(std::lround(lines));
            int32_t fullAgain = static_cast<int32_t>(std::lround(againF));
            int32_t fullDgain = static_cast<int32_t>(std::lround(dgainF));
            float fullSwDgain = static_cast<float>(std::clamp(
                fullEv / std::max(1.0, fullExpo * (fullAgain / 32.0) * (fullDgain / 256.0)), 1.0, 4.0));
            pipeline_.applyExposureGain(fullExpo, fullAgain, fullDgain);
            fullCaptureAe.exposureLines = fullExpo;
            fullCaptureAe.analogGain = fullAgain;
            fullCaptureAe.digitalGain = fullDgain;
            fullCaptureAe.swDgain = fullSwDgain;
            fullCaptureAe.appliedExposureNs = static_cast<int64_t>(fullExpo * fullLim.lineDurationNs);
            double isoMult = (fullAgain / std::max(1.0, static_cast<double>(fullLim.againMin))) *
                             (fullDgain / 256.0) * fullSwDgain;
            fullCaptureAe.appliedSensitivity = static_cast<int32_t>(std::llround(isoMult * 100.0));
            if (!nodes_.isFront && !hasFlashAe) {
                fullCaptureAe.bGain = std::clamp(fullCaptureAe.bGain * 0.90f, 0.70f, 6.50f);
            }
            // Discard 2 transition frames so new exposure & PLL latch cleanly without stalling preview queue
            RawFrameView skip{};
            for (int k = 0; k < 2 && !flushing_.load() && !stopWorker_; ++k) {
                if (pipeline_.dequeueFrame(&skip)) {
                    pipeline_.requeueFrame(skip.bufferIndex);
                }
            }
        } else {
            ALOGW("Full 16MP mode switch failed, falling back to %dx%d",
                  nodes_.previewWidth, nodes_.previewHeight);
        }
    } else if (!pipeline_.isStreaming()) {
        pipeline_.startStream(nodes_.previewWidth, nodes_.previewHeight, 3);
        sensorLimits_ = pipeline_.querySensorLimits();
        aeAwb_.reset(sensorLimits_);
        pipeline_.applyExposureGain(sensorLimits_.expoDef, sensorLimits_.againDef,
                                    sensorLimits_.dgainDef);
    }

    const int64_t t0Ns = monotonicNowNs();
    RawFrameView frame{};
    const bool dropStale = !switchedToFull;
    bool gotFrame = pipeline_.dequeueFrame(&frame, 2000, dropStale);
    const int64_t tDeqDoneNs = monotonicNowNs();
    int64_t tsNs = (gotFrame && frame.timestampNs > 0) ? frame.timestampNs : tDeqDoneNs;

    if (captureFlashFired) {
        if (params.flashMode == ANDROID_FLASH_MODE_TORCH) {
            setTorchSysfs(true, 4);
            flashTorchActive_ = true;
        } else {
            setTorchSysfs(false);
            flashTorchActive_ = false;
        }
    }
    if (!staticCfg_.hasFlash) {
        lastFlashState_ = ANDROID_FLASH_STATE_UNAVAILABLE;
    } else if (captureFlashFired || flashTorchActive_) {
        lastFlashState_ = ANDROID_FLASH_STATE_FIRED;
    } else {
        lastFlashState_ = ANDROID_FLASH_STATE_READY;
    }

    // Copy uncached WC DMA-BUF once into CPU-cached staging buffer, then release kernel VB2 buffer immediately
    RawFrameView cachedFrame = frame;
    const int64_t tStageStartNs = monotonicNowNs();
    if (gotFrame) {
        const uint16_t* staged = isp_.stageRaw(frame.data, frame.width, frame.height, frame.strideBytes);
        pipeline_.requeueFrame(frame.bufferIndex);
        if (staged) {
            cachedFrame.data = staged;
            cachedFrame.strideBytes = isp_.stagedStrideBytes();
        } else {
            gotFrame = false;
        }
    }

    const int64_t tStageDoneNs = monotonicNowNs();

    AeAwbResult aeRes = hasFlashAe ? flashAeRes : aeAwb_.current();
    if (gotFrame && !switchedToFull) {
        const AeAwbResult prevAe = aeAwb_.current();
        const bool allowFreezeAe =
            af_.scanning && (prevAe.aeState == ANDROID_CONTROL_AE_STATE_CONVERGED) &&
            (af_.frameCounter >= 12);
        aeRes = aeAwb_.updateFromRaw(cachedFrame.data, cachedFrame.width, cachedFrame.height,
                                     cachedFrame.strideBytes, params, !allowFreezeAe && (af_.frameCounter < 10),
                                     allowFreezeAe);
        if (!allowFreezeAe) {
            pipeline_.applyExposureGain(aeRes.exposureLines, aeRes.analogGain, aeRes.digitalGain);
        }
        stepAutofocus(params, cachedFrame);
    }

    // Dispatch SHUTTER notify first (required before buffers are consumed by framework)
    if (callback_) {
        ShutterMsg sm{};
        sm.frameNumber = req.frameNumber;
        sm.timestamp = tsNs;
        sm.readoutTimestamp = tsNs + 15000000LL;
        NotifyMsg nm;
        nm.set<NotifyMsg::Tag::shutter>(sm);
        callback_->notify({nm});
    }

    std::vector<StreamBuffer> outBuffers;
    outBuffers.reserve(req.outputs.size());
    for (size_t i = 0; i < req.outputs.size(); ++i) {
        const auto& qb = req.outputs[i];
        const auto& st = targetStreams[i];
        StreamBuffer sb{};
        sb.streamId = qb.streamId;
        sb.bufferId = qb.bufferId;
        sb.status = BufferStatus::ERROR;

        LockedOutput lo{};
        if (gotFrame && qb.handle && st.id >= 0 &&
            gralloc_.lockForWrite(qb.handle, st.width, st.height, st.format, &lo)) {
            int32_t blobBytes = 0;
            const AeAwbResult& outAe = switchedToFull ? fullCaptureAe : aeRes;
            bool ok = isp_.processOutput(cachedFrame.data, cachedFrame.width, cachedFrame.height,
                                         cachedFrame.strideBytes, staticCfg_.activeWidth,
                                         staticCfg_.activeHeight, nodes_.pattern, outAe, params,
                                         lo, &blobBytes);
            gralloc_.unlock(qb.handle);
            if (ok) sb.status = BufferStatus::OK;
        }
        outBuffers.push_back(std::move(sb));
    }

    const int64_t tIspDoneNs = monotonicNowNs();
    if (!switchedToFull && gotFrame) {
        if (perfWindowStartNs_ == 0) perfWindowStartNs_ = t0Ns;
        perfDeqSumNs_ += (tDeqDoneNs - t0Ns);
        perfStageSumNs_ += (tStageDoneNs - tStageStartNs);
        perfIspSumNs_ += (tIspDoneNs - tStageDoneNs);
        if (++perfFrames_ >= 60) {
            double winSec = std::max(1e-3, static_cast<double>(tIspDoneNs - perfWindowStartNs_) / 1e9);
            ALOGI("cam%d perf: %u frames in %.2fs (%.1f fps) avg deq=%.1fms stage=%.1fms isp=%.1fms rG=%.2f bG=%.2f iso=%d af=%d",
                  nodes_.cameraId, perfFrames_, winSec, perfFrames_ / winSec,
                  (perfDeqSumNs_ / 1e6) / perfFrames_,
                  (perfStageSumNs_ / 1e6) / perfFrames_,
                  (perfIspSumNs_ / 1e6) / perfFrames_,
                  aeRes.rGain, aeRes.bGain, aeRes.appliedSensitivity, af_.curPos);
            perfFrames_ = 0;
            perfWindowStartNs_ = tIspDoneNs;
            perfDeqSumNs_ = 0;
            perfStageSumNs_ = 0;
            perfIspSumNs_ = 0;
        }
    }

    if (switchedToFull) {
        isp_.releaseScratchBuffers();
        // Restore binned viewfinder stream cleanly for subsequent preview frames unless flushing/closing
        if (!flushing_.load() && !stopWorker_ &&
            pipeline_.startStream(nodes_.previewWidth, nodes_.previewHeight, 3)) {
            sensorLimits_ = pipeline_.querySensorLimits();
            pipeline_.applyExposureGain(aeRes.exposureLines, aeRes.analogGain, aeRes.digitalGain);
        }
    }

    if (callback_) {
        AidlCameraMetadata resultMeta = buildResultMetadata(params, aeRes, tsNs);
        CaptureResult cr{};
        cr.frameNumber = req.frameNumber;
        cr.partialResult = 1;
        cr.inputBuffer.streamId = -1;
        cr.outputBuffers = std::move(outBuffers);

        bool wroteFmq = false;
        if (resultQueue_ && resultQueue_->isValid() && !resultMeta.metadata.empty()) {
            std::lock_guard<std::mutex> fmqLk(resultQueueMutex_);
            if (resultQueue_->availableToWrite() >= resultMeta.metadata.size()) {
                if (resultQueue_->write(reinterpret_cast<const int8_t*>(resultMeta.metadata.data()),
                                        resultMeta.metadata.size())) {
                    cr.fmqResultSize = static_cast<int64_t>(resultMeta.metadata.size());
                    wroteFmq = true;
                }
            }
        }
        if (!wroteFmq) {
            cr.fmqResultSize = 0;
            cr.result = std::move(resultMeta);
        }

        std::vector<CaptureResult> results;
        results.push_back(std::move(cr));
        std::lock_guard<std::mutex> cbLk(callbackMutex_);
        callback_->processCaptureResult(results);
    }
}

IspRequestParams AidlCameraDeviceSession::parseRequestParams(const std::vector<uint8_t>& bytes) const {
    IspRequestParams p{};
    MetaReader r(bytes);
    if (!r.valid()) return p;

    r.getU8(ANDROID_CONTROL_MODE, &p.controlMode);
    r.getU8(ANDROID_CONTROL_AE_MODE, &p.aeMode);
    uint8_t u8v = 0;
    if (r.getU8(ANDROID_CONTROL_AE_LOCK, &u8v)) p.aeLock = (u8v == ANDROID_CONTROL_AE_LOCK_ON);
    r.getI32(ANDROID_CONTROL_AE_EXPOSURE_COMPENSATION, &p.aeExposureComp);
    r.getU8(ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, &p.aePrecaptureTrigger);
    r.getU8(ANDROID_CONTROL_AWB_MODE, &p.awbMode);
    if (r.getU8(ANDROID_CONTROL_AWB_LOCK, &u8v)) p.awbLock = (u8v == ANDROID_CONTROL_AWB_LOCK_ON);
    r.getU8(ANDROID_CONTROL_AF_MODE, &p.afMode);
    r.getU8(ANDROID_CONTROL_AF_TRIGGER, &p.afTrigger);
    r.getU8(ANDROID_FLASH_MODE, &p.flashMode);
    r.getF32(ANDROID_LENS_FOCUS_DISTANCE, &p.focusDistance);
    int32_t afReg[5] = {0, 0, 0, 0, 0};
    if (r.getI32(ANDROID_CONTROL_AF_REGIONS, afReg, 5) && afReg[4] > 0 && afReg[2] > afReg[0] && afReg[3] > afReg[1]) {
        p.hasAfRegion = true;
        p.afX = afReg[0];
        p.afY = afReg[1];
        p.afW = afReg[2] - afReg[0];
        p.afH = afReg[3] - afReg[1];
    }
    r.getF32(ANDROID_CONTROL_ZOOM_RATIO, &p.zoomRatio);
    int32_t rect[4] = {0, 0, 0, 0};
    if (r.getI32(ANDROID_SCALER_CROP_REGION, rect, 4) && rect[2] > 0 && rect[3] > 0) {
        p.hasCropRegion = true;
        p.cropX = rect[0]; p.cropY = rect[1];
        p.cropW = rect[2]; p.cropH = rect[3];
    }
    r.getI64(ANDROID_SENSOR_EXPOSURE_TIME, &p.manualExposureNs);
    r.getI32(ANDROID_SENSOR_SENSITIVITY, &p.manualSensitivity);
    r.getU8(ANDROID_JPEG_QUALITY, &p.jpegQuality);
    r.getI32(ANDROID_JPEG_ORIENTATION, &p.jpegOrientation);
    return p;
}

void AidlCameraDeviceSession::stepAutofocus(const IspRequestParams& p, const RawFrameView& frame) {
    if (!af_.enabled) {
        af_.moving = false;
        af_.afState = ANDROID_CONTROL_AF_STATE_INACTIVE;
        return;
    }

    ++af_.frameCounter;
    const bool isCaf = (p.afMode == ANDROID_CONTROL_AF_MODE_CONTINUOUS_PICTURE ||
                        p.afMode == ANDROID_CONTROL_AF_MODE_CONTINUOUS_VIDEO);
    const bool isTriggerMode = (p.afMode == ANDROID_CONTROL_AF_MODE_AUTO ||
                                p.afMode == ANDROID_CONTROL_AF_MODE_MACRO);

    if (p.afMode == ANDROID_CONTROL_AF_MODE_OFF) {
        af_.scanning = false;
        af_.moving = false;
        af_.locked = false;
        af_.activeTrigger = false;
        af_.afState = ANDROID_CONTROL_AF_STATE_INACTIVE;
        float maxD = std::max(1.0f, staticCfg_.minFocusDistance);
        int32_t target = af_.lensMin + static_cast<int32_t>(
            std::lround(std::clamp(p.focusDistance / maxD, 0.0f, 1.0f) * (af_.lensMax - af_.lensMin)));
        if (target != af_.curPos && pipeline_.setFocusPos(target)) {
            af_.curPos = target;
            af_.moving = true;
        }
        af_.prevTrigger = p.afTrigger;
        return;
    }

    const bool wasTriggerMode = (af_.prevAfMode == ANDROID_CONTROL_AF_MODE_AUTO ||
                                 af_.prevAfMode == ANDROID_CONTROL_AF_MODE_MACRO);
    if (af_.locked && wasTriggerMode && isCaf && !p.hasAfRegion) {
        af_.locked = false;
        af_.activeTrigger = false;
    }
    af_.prevAfMode = p.afMode;

    if (p.afTrigger == ANDROID_CONTROL_AF_TRIGGER_CANCEL &&
        af_.prevTrigger != ANDROID_CONTROL_AF_TRIGGER_CANCEL) {
        af_.scanning = false;
        af_.moving = false;
        af_.locked = false;
        af_.activeTrigger = false;
        af_.pendingPos = -1;
        af_.afState = isCaf ? ANDROID_CONTROL_AF_STATE_PASSIVE_FOCUSED : ANDROID_CONTROL_AF_STATE_INACTIVE;
        af_.prevTrigger = p.afTrigger;
        return;
    }

    auto moveLensTo = [&](int32_t pos) {
        af_.lastMoveDelta = std::abs(pos - af_.curPos);
        pipeline_.setFocusPos(pos);
        af_.curPos = pos;
        af_.pendingPos = pos;
        af_.settleHold = (af_.lastMoveDelta > 160) ? 2 : 1;
        af_.moveCmdNs = monotonicNowNs();
        af_.waitFrames = 0;
        af_.moving = true;
    };

    auto startSweep = [&](bool activeTrig) {
        af_.scanning = true;
        af_.activeTrigger = activeTrig;
        af_.locked = false;
        af_.finePass = false;
        af_.fineExtended = false;
        af_.fineDir = 0;
        af_.bestScore = -1.0;
        af_.bestPos = af_.curPos;
        af_.scanIdx = 0;
        af_.sceneShiftCount = 0;
        static constexpr int kCoarse[9] = {20, 75, 130, 185, 240, 295, 355, 420, 485};
        af_.candidates.clear();
        const bool reverse = (af_.curPos >= 255);
        for (int idx = 0; idx < 9; ++idx) {
            int pos = kCoarse[reverse ? (8 - idx) : idx];
            int32_t clamped = std::clamp(pos, af_.lensMin, af_.lensMax);
            if (af_.candidates.empty() || af_.candidates.back() != clamped) {
                af_.candidates.push_back(clamped);
            }
        }
        ALOGI("Camera %d AF sweep start (active=%d, cur=%d, dir=%s, roi=%d [%d,%d %dx%d])",
              nodes_.cameraId, activeTrig ? 1 : 0, af_.curPos, reverse ? "down" : "up",
              p.hasAfRegion ? 1 : 0, p.afX, p.afY, p.afW, p.afH);
        moveLensTo(af_.candidates[0]);
        af_.afState = activeTrig ? ANDROID_CONTROL_AF_STATE_ACTIVE_SCAN
                                 : ANDROID_CONTROL_AF_STATE_PASSIVE_SCAN;
    };

    const int32_t curCx = p.afX + p.afW / 2;
    const int32_t curCy = p.afY + p.afH / 2;
    const int32_t prevCx = af_.lastAfX + af_.lastAfW / 2;
    const int32_t prevCy = af_.lastAfY + af_.lastAfH / 2;
    const int32_t shiftThresh = std::max(48, staticCfg_.activeWidth / 20);
    const bool afRegionMoved = p.hasAfRegion &&
        (!af_.lastHasAfReg ||
         std::abs(curCx - prevCx) > shiftThresh ||
         std::abs(curCy - prevCy) > shiftThresh);
    af_.lastHasAfReg = p.hasAfRegion;
    af_.lastAfX = p.afX;
    af_.lastAfY = p.afY;
    af_.lastAfW = p.afW;
    af_.lastAfH = p.afH;

    const bool triggerStarted = (p.afTrigger == ANDROID_CONTROL_AF_TRIGGER_START &&
                                 af_.prevTrigger != ANDROID_CONTROL_AF_TRIGGER_START);
    af_.prevTrigger = p.afTrigger;

    const double score = computeFocusSharpness(
        frame.data, frame.width, frame.height, frame.strideBytes,
        staticCfg_.activeWidth, staticCfg_.activeHeight, nodes_.pattern, p);

    if (triggerStarted && (isTriggerMode || isCaf)) {
        const int64_t nowNs = monotonicNowNs();
        const bool stableConverge =
            (af_.lastConvergeNs > 0 && (nowNs - af_.lastConvergeNs) < 15000000000LL &&
             af_.sceneShiftCount == 0 && af_.refScore > 0.0 &&
             score >= af_.refScore * 0.72 && score <= af_.refScore * 1.45);
        if (!afRegionMoved && !af_.scanning && af_.initSweepDone && (af_.locked || stableConverge)) {
            af_.locked = true;
            af_.activeTrigger = true;
            af_.afState = ANDROID_CONTROL_AF_STATE_FOCUSED_LOCKED;
            ALOGI("Camera %d AF trigger kept sharp pos=%d (score=%.4f ref=%.4f)",
                  nodes_.cameraId, af_.bestPos, score, af_.refScore);
            return;
        }
        startSweep(true);
        return;
    }

    if (afRegionMoved && (isCaf || isTriggerMode)) {
        startSweep(af_.activeTrigger || (p.afTrigger == ANDROID_CONTROL_AF_TRIGGER_START));
        return;
    }

    if (!af_.scanning && isCaf && !af_.locked && !af_.initSweepDone && (af_.frameCounter >= 20 || (af_.frameCounter >= 10 && aeAwb_.current().aeState == ANDROID_CONTROL_AE_STATE_CONVERGED))) {
        af_.initSweepDone = true;
        startSweep(false);
        return;
    }

    if (af_.scanning) {
        ++af_.waitFrames;
        if (af_.settleHold > 0) {
            --af_.settleHold;
            return;
        }
        if (af_.scanIdx == 0 && !af_.finePass &&
            aeAwb_.current().aeState != ANDROID_CONTROL_AE_STATE_CONVERGED && af_.waitFrames < 8) {
            return;
        }
        const int64_t reqSettleNs = (af_.lastMoveDelta > 160) ? 105000000LL : 65000000LL;
        if (frame.timestampNs > 0 && af_.moveCmdNs > 0 &&
            frame.timestampNs < af_.moveCmdNs + reqSettleNs && af_.waitFrames < 3) {
            return;
        }
        ALOGI("Camera %d AF step%s pos=%d score=%.4f",
              nodes_.cameraId, af_.finePass ? "(fine)" : "", af_.pendingPos, score);
        if (score > af_.bestScore) {
            af_.bestScore = score;
            af_.bestPos = af_.pendingPos;
            af_.fineDir = 0;
        } else if (!af_.finePass && af_.bestScore >= 0.25 && score < af_.bestScore * 0.72) {
            ++af_.fineDir;  // count monotonic post-peak drops for early coarse termination
        }
        ++af_.scanIdx;
        const bool earlyPeakFound = (!af_.finePass && af_.scanIdx >= 4 && af_.fineDir >= 2);
        if (!earlyPeakFound && af_.scanIdx < af_.candidates.size()) {
            moveLensTo(af_.candidates[af_.scanIdx]);
            af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_ACTIVE_SCAN
                                            : ANDROID_CONTROL_AF_STATE_PASSIVE_SCAN;
            return;
        }
        if (!af_.finePass) {
            af_.finePass = true;
            af_.fineDir = 0;
            static constexpr int kFineOffsets[5] = {-28, -14, 0, 14, 28};
            af_.candidates.clear();
            const int32_t anchor = af_.bestPos;
            const bool revFine = (af_.curPos > anchor);
            for (int i = 0; i < 5; ++i) {
                int off = kFineOffsets[revFine ? (4 - i) : i];
                int32_t pos = std::clamp(anchor + off, af_.lensMin, af_.lensMax);
                if (af_.candidates.empty() || af_.candidates.back() != pos) {
                    af_.candidates.push_back(pos);
                }
            }
            af_.bestScore = -1.0;
            af_.scanIdx = 0;
            moveLensTo(af_.candidates[0]);
            af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_ACTIVE_SCAN
                                            : ANDROID_CONTROL_AF_STATE_PASSIVE_SCAN;
            return;
        }

        if (!af_.fineExtended && af_.candidates.size() >= 3) {
            int32_t step = 0;
            if (af_.bestPos == af_.candidates.front() && af_.bestPos > af_.lensMin &&
                af_.bestPos < af_.lensMax) {
                step = (af_.candidates.front() < af_.candidates.back()) ? -14 : 14;
            } else if (af_.bestPos == af_.candidates.back() && af_.bestPos > af_.lensMin &&
                       af_.bestPos < af_.lensMax) {
                step = (af_.candidates.back() > af_.candidates.front()) ? 14 : -14;
            }
            if (step != 0) {
                af_.fineExtended = true;
                int32_t next1 = std::clamp(af_.bestPos + step, af_.lensMin, af_.lensMax);
                int32_t next2 = std::clamp(af_.bestPos + 2 * step, af_.lensMin, af_.lensMax);
                if (next1 != af_.bestPos) {
                    af_.candidates.clear();
                    af_.candidates.push_back(next1);
                    if (next2 != next1) af_.candidates.push_back(next2);
                    af_.scanIdx = 0;
                    moveLensTo(af_.candidates[0]);
                    af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_ACTIVE_SCAN
                                                    : ANDROID_CONTROL_AF_STATE_PASSIVE_SCAN;
                    return;
                }
            }
        }

        // Peak found; move lens cleanly to best position and lock/converge
        pipeline_.setFocusPos(af_.bestPos);
        af_.curPos = af_.bestPos;
        af_.scanning = false;
        af_.moving = false;
        af_.initSweepDone = true;
        af_.refScore = std::max(af_.bestScore, 1e-6);
        af_.postLockSettle = 3;
        af_.sceneShiftCount = 0;
        af_.lastConvergeNs = monotonicNowNs();
        af_.locked = af_.activeTrigger;
        af_.afState = af_.activeTrigger ? ANDROID_CONTROL_AF_STATE_FOCUSED_LOCKED
                                        : ANDROID_CONTROL_AF_STATE_PASSIVE_FOCUSED;
        ALOGI("Camera %d AF converged: pos=%d score=%.4f (active=%d)",
              nodes_.cameraId, af_.bestPos, af_.bestScore, af_.activeTrigger ? 1 : 0);
        return;
    }

    af_.moving = false;
    if (af_.postLockSettle > 0) {
        if (--af_.postLockSettle == 0) {
            af_.refScore = std::max(score, 1e-6);
            af_.sceneShiftCount = 0;
        }
    } else if (isCaf && !af_.locked && af_.initSweepDone && af_.refScore > 0.0) {
        if (score < af_.refScore * 0.65 || score > af_.refScore * 1.55) {
            if (++af_.sceneShiftCount >= 10) {
                startSweep(false);
                return;
            }
        } else {
            af_.sceneShiftCount = 0;
        }
        af_.afState = ANDROID_CONTROL_AF_STATE_PASSIVE_FOCUSED;
    } else if (af_.locked) {
        af_.afState = ANDROID_CONTROL_AF_STATE_FOCUSED_LOCKED;
    } else if (isTriggerMode) {
        af_.afState = af_.initSweepDone ? ANDROID_CONTROL_AF_STATE_FOCUSED_LOCKED
                                        : ANDROID_CONTROL_AF_STATE_INACTIVE;
    }
}

AidlCameraMetadata AidlCameraDeviceSession::buildResultMetadata(const IspRequestParams& p,
                                                                const AeAwbResult& ae,
                                                                int64_t timestampNs) const {
    MetaBuilder b(48, 512);
    b.addU8(ANDROID_COLOR_CORRECTION_ABERRATION_MODE, ANDROID_COLOR_CORRECTION_ABERRATION_MODE_OFF);
    b.addU8(ANDROID_CONTROL_AE_ANTIBANDING_MODE, ANDROID_CONTROL_AE_ANTIBANDING_MODE_AUTO);
    b.addI32(ANDROID_CONTROL_AE_EXPOSURE_COMPENSATION, p.aeExposureComp);
    b.addU8(ANDROID_CONTROL_AE_LOCK,
            p.aeLock ? ANDROID_CONTROL_AE_LOCK_ON : ANDROID_CONTROL_AE_LOCK_OFF);
    b.addU8(ANDROID_CONTROL_AE_MODE, p.aeMode);
    b.addU8(ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER, ANDROID_CONTROL_AE_PRECAPTURE_TRIGGER_IDLE);
    b.addU8(ANDROID_CONTROL_AE_STATE, ae.aeState);
    const int32_t fpsRange[] = {15, 30};
    b.add(ANDROID_CONTROL_AE_TARGET_FPS_RANGE, fpsRange, 2);

    b.addU8(ANDROID_CONTROL_AF_MODE, staticCfg_.hasAutofocus ? p.afMode : ANDROID_CONTROL_AF_MODE_OFF);
    b.addU8(ANDROID_CONTROL_AF_STATE, staticCfg_.hasAutofocus ? af_.afState : ANDROID_CONTROL_AF_STATE_INACTIVE);
    b.addU8(ANDROID_CONTROL_AF_TRIGGER, ANDROID_CONTROL_AF_TRIGGER_IDLE);
    if (staticCfg_.hasAutofocus && p.hasAfRegion) {
        const int32_t afRegOut[5] = {p.afX, p.afY, p.afX + p.afW, p.afY + p.afH, 1000};
        b.add(ANDROID_CONTROL_AF_REGIONS, afRegOut, 5);
    } else {
        const int32_t zeroReg[5] = {0, 0, 0, 0, 0};
        b.add(ANDROID_CONTROL_AF_REGIONS, zeroReg, 5);
    }
    b.addU8(ANDROID_CONTROL_AWB_LOCK,
            p.awbLock ? ANDROID_CONTROL_AWB_LOCK_ON : ANDROID_CONTROL_AWB_LOCK_OFF);
    b.addU8(ANDROID_CONTROL_AWB_MODE, p.awbMode);
    b.addU8(ANDROID_CONTROL_AWB_STATE, ae.awbState);
    b.addU8(ANDROID_CONTROL_CAPTURE_INTENT, ANDROID_CONTROL_CAPTURE_INTENT_PREVIEW);
    b.addU8(ANDROID_CONTROL_EFFECT_MODE, ANDROID_CONTROL_EFFECT_MODE_OFF);
    b.addU8(ANDROID_CONTROL_MODE, p.controlMode);
    b.addU8(ANDROID_CONTROL_SCENE_MODE, ANDROID_CONTROL_SCENE_MODE_DISABLED);
    b.addU8(ANDROID_CONTROL_VIDEO_STABILIZATION_MODE, ANDROID_CONTROL_VIDEO_STABILIZATION_MODE_OFF);
    b.addF32(ANDROID_CONTROL_ZOOM_RATIO, p.zoomRatio);

    b.addU8(ANDROID_EDGE_MODE, ANDROID_EDGE_MODE_FAST);
    b.addU8(ANDROID_FLASH_MODE, staticCfg_.hasFlash ? p.flashMode : ANDROID_FLASH_MODE_OFF);
    b.addU8(ANDROID_FLASH_STATE, staticCfg_.hasFlash ? lastFlashState_ : ANDROID_FLASH_STATE_UNAVAILABLE);
    b.addI32(ANDROID_JPEG_ORIENTATION, p.jpegOrientation);
    b.addU8(ANDROID_JPEG_QUALITY, p.jpegQuality);

    float focusDiopters = 0.0f;
    if (staticCfg_.hasAutofocus && af_.lensMax > af_.lensMin) {
        focusDiopters = staticCfg_.minFocusDistance *
                        static_cast<float>(af_.curPos - af_.lensMin) /
                        static_cast<float>(af_.lensMax - af_.lensMin);
    }
    b.addF32(ANDROID_LENS_APERTURE, staticCfg_.apertureF);
    b.addF32(ANDROID_LENS_FOCAL_LENGTH, staticCfg_.focalLengthMm);
    b.addF32(ANDROID_LENS_FOCUS_DISTANCE, focusDiopters);
    b.addU8(ANDROID_LENS_STATE, (staticCfg_.hasAutofocus && af_.moving)
                                    ? ANDROID_LENS_STATE_MOVING
                                    : ANDROID_LENS_STATE_STATIONARY);
    b.addU8(ANDROID_NOISE_REDUCTION_MODE, ANDROID_NOISE_REDUCTION_MODE_FAST);

    const int32_t crop[] = {
        p.hasCropRegion ? p.cropX : 0,
        p.hasCropRegion ? p.cropY : 0,
        p.hasCropRegion ? p.cropW : staticCfg_.activeWidth,
        p.hasCropRegion ? p.cropH : staticCfg_.activeHeight,
    };
    b.add(ANDROID_SCALER_CROP_REGION, crop, 4);

    b.addI64(ANDROID_SENSOR_EXPOSURE_TIME, ae.appliedExposureNs);
    b.addI64(ANDROID_SENSOR_FRAME_DURATION, 33333333LL);
    b.addI32(ANDROID_SENSOR_SENSITIVITY, ae.appliedSensitivity);
    b.addI64(ANDROID_SENSOR_TIMESTAMP, timestampNs);
    b.addU8(ANDROID_STATISTICS_FACE_DETECT_MODE, ANDROID_STATISTICS_FACE_DETECT_MODE_OFF);
    b.addU8(ANDROID_STATISTICS_SCENE_FLICKER, ANDROID_STATISTICS_SCENE_FLICKER_NONE);
    return b.buildAidl();
}

// ---------------- AidlCameraDevice ----------------

AidlCameraDevice::AidlCameraDevice(const V4l2DeviceNodes& nodes)
    : nodes_(nodes), staticCfg_(makeStaticConfig(nodes)) {}

std::string AidlCameraDevice::deviceName() const {
    return "device@1.3/internal/" + std::to_string(nodes_.cameraId);
}

CameraStaticConfig AidlCameraDevice::makeStaticConfig(const V4l2DeviceNodes& n) {
    CameraStaticConfig c{};
    c.cameraId = n.cameraId;
    c.isFront = n.isFront;
    c.activeWidth = n.fullWidth;
    c.activeHeight = n.fullHeight;
    c.sensorOrientation = n.isFront ? 270 : 90;
    c.physicalWidthMm = n.isFront ? 3.49f : 5.96f;
    c.physicalHeightMm = n.isFront ? 2.63f : 3.36f;
    c.focalLengthMm = n.isFront ? 2.2f : 4.3f;
    c.apertureF = 1.9f;
    c.maxJpegSize = n.hasHwIsp ? (4 * 1024 * 1024)
                               : (n.isFront ? (4 * 1024 * 1024) : (12 * 1024 * 1024));
    c.hasFlash = !n.isFront && hasTorchSysfs();
    c.hasAutofocus = !n.isFront && (n.hasHwIsp || !n.lensSubdev.empty());
    c.minFocusDistance = c.hasAutofocus ? 10.0f : 0.0f;

    const int32_t maxStreamW = n.hasHwIsp ? std::min(c.activeWidth, n.ispMaxWidth) : c.activeWidth;
    const int32_t maxStreamH = n.hasHwIsp ? std::min(c.activeHeight, n.ispMaxHeight) : c.activeHeight;
    const int64_t blobStallNs = n.hasHwIsp ? 50000000LL : 200000000LL;

    auto addFmtSet = [&](int32_t w, int32_t h, bool jpegOnly) {
        if (w > maxStreamW || h > maxStreamH) return;
        c.streams.push_back({static_cast<int32_t>(PixelFormat::BLOB), w, h, 33333333LL, blobStallNs});
        if (!jpegOnly) {
            c.streams.push_back(
                {static_cast<int32_t>(PixelFormat::YCBCR_420_888), w, h, 33333333LL, 0LL});
            c.streams.push_back(
                {static_cast<int32_t>(PixelFormat::IMPLEMENTATION_DEFINED), w, h, 33333333LL, 0LL});
        }
    };

    if (n.hasHwIsp) {
        if (n.isFront) {
            addFmtSet(1920, 1080, false);
            addFmtSet(1440, 1080, false);
            addFmtSet(1280, 960, false);
            addFmtSet(1280, 720, false);
            addFmtSet(960, 720, false);
            addFmtSet(640, 480, false);
            addFmtSet(320, 240, false);
        } else {
            addFmtSet(3840, 2160, true);
            addFmtSet(2560, 1440, false);
            addFmtSet(1920, 1080, false);
            addFmtSet(1440, 1080, false);
            addFmtSet(1280, 720, false);
            addFmtSet(960, 720, false);
            addFmtSet(640, 480, false);
            addFmtSet(320, 240, false);
        }
    } else if (n.isFront) {
        addFmtSet(2592, 1944, true);
        addFmtSet(2560, 1920, true);
        addFmtSet(1920, 1080, false);
        addFmtSet(1440, 1080, false);
        addFmtSet(1280, 720, false);
        addFmtSet(960, 720, false);
        addFmtSet(640, 480, false);
        addFmtSet(320, 240, false);
    } else {
        addFmtSet(5312, 2988, true);
        addFmtSet(4000, 3000, true);
        addFmtSet(3264, 2448, true);
        addFmtSet(2560, 1440, false);
        addFmtSet(1920, 1080, false);
        addFmtSet(1440, 1080, false);
        addFmtSet(1280, 720, false);
        addFmtSet(960, 720, false);
        addFmtSet(640, 480, false);
        addFmtSet(320, 240, false);
    }
    return c;
}

ScopedAStatus AidlCameraDevice::getCameraCharacteristics(AidlCameraMetadata* _aidl_return) {
    *_aidl_return = buildStaticCharacteristics(staticCfg_);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::getPhysicalCameraCharacteristics(const std::string& /*id*/,
                                                                 AidlCameraMetadata* /*out*/) {
    return serviceErr(CamStatus::ILLEGAL_ARGUMENT, "Not a logical multi-camera");
}

ScopedAStatus AidlCameraDevice::getResourceCost(CameraResourceCost* _aidl_return) {
    CameraResourceCost rc{};
    rc.resourceCost = 100;
    *_aidl_return = std::move(rc);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::isStreamCombinationSupported(const StreamConfiguration& in_streams,
                                                             bool* _aidl_return) {
    *_aidl_return = isValidStreamConfig(staticCfg_, in_streams);
    return ScopedAStatus::ok();
}

void AidlCameraDevice::setTorchStatusCallback(TorchStatusCb cb) {
    std::lock_guard<std::mutex> lk(torchMutex_);
    torchCb_ = std::move(cb);
}

void AidlCameraDevice::onSessionClosed() {
    TorchStatusCb cb;
    {
        std::lock_guard<std::mutex> lk(torchMutex_);
        if (!staticCfg_.hasFlash) return;
        torchOn_ = false;
        cb = torchCb_;
    }
    if (cb) cb(deviceName(), true, false);
}

ScopedAStatus AidlCameraDevice::open(const std::shared_ptr<ICameraDeviceCallback>& in_callback,
                                     std::shared_ptr<ICameraDeviceSession>* _aidl_return) {
    if (!in_callback) {
        return serviceErr(CamStatus::ILLEGAL_ARGUMENT, "Null callback");
    }
    std::lock_guard<std::mutex> lk(openMutex_);
    if (auto existing = activeSession_.lock()) {
        existing->close();
        activeSession_.reset();
    }

    if (staticCfg_.hasFlash) {
        TorchStatusCb cb;
        {
            std::lock_guard<std::mutex> tlk(torchMutex_);
            if (torchOn_) {
                setTorchSysfs(false);
                torchOn_ = false;
            }
            cb = torchCb_;
        }
        if (cb) cb(deviceName(), false, false);
    }

    auto session = ::ndk::SharedRefBase::make<AidlCameraDeviceSession>(
        nodes_, staticCfg_, in_callback, [this]() { onSessionClosed(); });
    if (!session->initialize()) {
        onSessionClosed();
        return serviceErr(CamStatus::INTERNAL_ERROR, "Failed to initialize V4L2 camera session");
    }
    activeSession_ = session;
    *_aidl_return = session;
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::openInjectionSession(
    const std::shared_ptr<ICameraDeviceCallback>& /*cb*/,
    std::shared_ptr<ICameraInjectionSession>* _aidl_return) {
    *_aidl_return = nullptr;
    return serviceErr(CamStatus::OPERATION_NOT_SUPPORTED, "Injection not supported");
}

ScopedAStatus AidlCameraDevice::setTorchMode(bool on) {
    if (!staticCfg_.hasFlash) {
        return serviceErr(CamStatus::OPERATION_NOT_SUPPORTED, "Camera has no flash unit");
    }
    {
        std::lock_guard<std::mutex> olk(openMutex_);
        if (activeSession_.lock()) {
            return serviceErr(CamStatus::CAMERA_IN_USE, "Camera device in use");
        }
    }
    TorchStatusCb cb;
    {
        std::lock_guard<std::mutex> tlk(torchMutex_);
        if (!setTorchSysfs(on, on ? torchLevel_ : 0)) {
            return serviceErr(CamStatus::INTERNAL_ERROR, "Failed to control flash sysfs");
        }
        torchOn_ = on;
        cb = torchCb_;
    }
    if (cb) cb(deviceName(), true, on);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::turnOnTorchWithStrengthLevel(int32_t level) {
    if (!staticCfg_.hasFlash) {
        return serviceErr(CamStatus::OPERATION_NOT_SUPPORTED, "Camera has no flash unit");
    }
    if (level < 1 || level > 15) {
        return serviceErr(CamStatus::ILLEGAL_ARGUMENT, "Invalid torch strength level");
    }
    {
        std::lock_guard<std::mutex> olk(openMutex_);
        if (activeSession_.lock()) {
            return serviceErr(CamStatus::CAMERA_IN_USE, "Camera device in use");
        }
    }
    TorchStatusCb cb;
    {
        std::lock_guard<std::mutex> tlk(torchMutex_);
        if (!setTorchSysfs(true, level)) {
            return serviceErr(CamStatus::INTERNAL_ERROR, "Failed to control flash sysfs");
        }
        torchLevel_ = level;
        torchOn_ = true;
        cb = torchCb_;
    }
    if (cb) cb(deviceName(), true, true);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::getTorchStrengthLevel(int32_t* _aidl_return) {
    if (!staticCfg_.hasFlash) {
        *_aidl_return = 0;
        return serviceErr(CamStatus::OPERATION_NOT_SUPPORTED, "Camera has no flash unit");
    }
    std::lock_guard<std::mutex> tlk(torchMutex_);
    *_aidl_return = torchOn_ ? torchLevel_ : 0;
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::constructDefaultRequestSettings(RequestTemplate in_type,
                                                                AidlCameraMetadata* _aidl_return) {
    *_aidl_return = buildDefaultRequest(staticCfg_, in_type);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::isStreamCombinationWithSettingsSupported(
    const StreamConfiguration& in_streams, bool* _aidl_return) {
    *_aidl_return = isValidStreamConfig(staticCfg_, in_streams);
    return ScopedAStatus::ok();
}

ScopedAStatus AidlCameraDevice::getSessionCharacteristics(
    const StreamConfiguration& in_sessionConfig, AidlCameraMetadata* _aidl_return) {
    if (!isValidStreamConfig(staticCfg_, in_sessionConfig)) {
        return serviceErr(CamStatus::ILLEGAL_ARGUMENT, "Invalid session stream configuration");
    }
    *_aidl_return = buildSessionCharacteristics(staticCfg_);
    return ScopedAStatus::ok();
}

}  // namespace s6cam
