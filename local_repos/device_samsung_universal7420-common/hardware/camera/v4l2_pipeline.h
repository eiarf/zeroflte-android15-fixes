#pragma once

#include "soft_isp.h"
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace s6cam {

struct V4l2DeviceNodes {
    int32_t cameraId = 0;
    bool isFront = false;
    bool hasHwIsp = false;
    std::string sensorName;
    std::string mediaDev;
    std::string videoDev;      // Active capture node (/dev/video40-41 for HW ISP, or fimc-lite raw)
    std::string rawVideoDev;   // Raw FIMC-LITE capture node (/dev/video0-1)
    std::string csisSubdev;
    std::string sensorSubdev;
    std::string lensSubdev;    // Optional AF VCM subdev (e.g., ak7375)
    BayerPattern pattern = BayerPattern::GRBG;
    uint32_t mbusCode = 0;
    uint32_t v4l2PixFmt = 0;
    int32_t sensorPreviewWidth = 2664;
    int32_t sensorPreviewHeight = 1500;
    int32_t previewWidth = 2664;
    int32_t previewHeight = 1500;
    int32_t fullWidth = 5328;
    int32_t fullHeight = 3000;
    int32_t ispMaxWidth = 1920;
    int32_t ispMaxHeight = 1080;
    uint32_t sensorEntityId = 0;
    uint32_t csisEntityId = 0;
    uint32_t videoEntityId = 0;
    uint32_t rawVideoEntityId = 0;
    uint32_t lensEntityId = 0;
};

struct RawFrameView {
    const uint16_t* data = nullptr;     // Raw Bayer10 frame (when !isYuv)
    const uint8_t* yuvData = nullptr;   // Contiguous NV12/NV21 frame (when isYuv)
    bool isYuv = false;
    uint32_t pixFmt = 0;
    int32_t width = 0;
    int32_t height = 0;
    int32_t strideBytes = 0;
    uint32_t bufferIndex = 0;
    int64_t timestampNs = 0;
};

struct IspTelemetry {
    int64_t exposureNs = 16666666LL;
    int32_t iso = 100;
    uint32_t afStatus = 0;  // V4L2_AUTO_FOCUS_STATUS_* bitmask
    int32_t afStateRaw = 0;
    bool valid = false;
};

/**
 * Discovers mainline Exynos7420 V4L2/MediaController camera pipelines dynamically.
 * Prefers Hardware FIMC-IS ISP (exynos7-is-scp -> /dev/video40, /dev/video41)
 * and falls back automatically to raw FIMC-LITE capture if FIMC-IS is absent.
 */
std::vector<V4l2DeviceNodes> discoverV4l2Cameras();

/**
 * Manages open FDs, media links, subdev pad formats, VB2 MMAP buffers, and V4L2 controls
 * for a single Exynos7420 FIMC-IS hardware ISP or FIMC-LITE raw camera pipeline.
 */
class V4l2Pipeline {
public:
    explicit V4l2Pipeline(const V4l2DeviceNodes& nodes);
    ~V4l2Pipeline();

    V4l2Pipeline(const V4l2Pipeline&) = delete;
    V4l2Pipeline& operator=(const V4l2Pipeline&) = delete;

    const V4l2DeviceNodes& nodes() const { return nodes_; }

    bool openNodes();
    void closeNodes();

    bool startStream(int32_t width, int32_t height, uint32_t reqBufCount);
    void stopStream();
    bool isStreaming() const { return streaming_; }
    int32_t currentWidth() const { return curW_; }
    int32_t currentHeight() const { return curH_; }
    uint32_t currentPixFmt() const { return curPixFmt_; }

    SensorCtrlLimits querySensorLimits();
    void applyExposureGain(int32_t exposureLines, int32_t again, int32_t dgain);

    // Hardware FIMC-IS ISP (exynos7-fimc-is.ko) 3A & AF controls
    void applyIspControls(const IspRequestParams& params, bool hasAf);
    bool readIspTelemetry(IspTelemetry* out);

    bool setFocusPos(int32_t focusPos);
    bool getFocusRange(int32_t* minVal, int32_t* maxVal);

    bool dequeueFrame(RawFrameView* outFrame, int timeoutMs = 2000, bool dropStale = true);
    bool requeueFrame(uint32_t bufferIndex);

private:
    struct MmapBuf {
        void* ptr = nullptr;
        size_t length = 0;
    };

    bool setPipelineLinks(bool enable);
    bool enableMediaLinks();
    bool disableMediaLinks();
    bool setSubdevPadFormat(int fd, uint32_t pad, int32_t width, int32_t height,
                            uint32_t code, uint32_t* outAppliedCode = nullptr);
    bool queryCtrl(int fd, uint32_t cid, int64_t* minV, int64_t* maxV, int64_t* defV, int64_t* curV);
    bool getCtrl(int fd, uint32_t cid, int32_t* outVal);
    bool setCtrl(int fd, uint32_t cid, int32_t val);

    V4l2DeviceNodes nodes_;
    int mediaFd_ = -1;
    int videoFd_ = -1;
    int csisFd_ = -1;
    int sensorFd_ = -1;
    int lensFd_ = -1;

    bool streaming_ = false;
    bool oisActive_ = false;
    int32_t curW_ = 0;
    int32_t curH_ = 0;
    int32_t curStrideBytes_ = 0;
    uint32_t curPixFmt_ = 0;
    std::vector<MmapBuf> buffers_;

    int32_t lastExpo_ = -1;
    int32_t lastAgain_ = -1;
    int32_t lastDgain_ = -1;

    // Cached HW ISP control states to avoid redundant V4L2 ioctls per frame
    int32_t lastIspEvIdx_ = -100;
    int32_t lastIspAeManual_ = -1;
    int32_t lastIspManualExpUs_ = -1;
    int32_t lastIspIsoAuto_ = -1;
    int32_t lastIspManualIso_ = -1;
    int32_t lastIspAwbAuto_ = -1;
    int32_t lastIspWbTemp_ = -1;
    int32_t lastIspFocusAuto_ = -1;
    int32_t lastIspManualFocus_ = -1;
    uint8_t lastIspAfTrigger_ = 0;
};

}  // namespace s6cam
