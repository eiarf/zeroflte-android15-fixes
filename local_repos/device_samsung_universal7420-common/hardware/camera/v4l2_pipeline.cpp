#define LOG_TAG "s6cam_v4l2"
#include "v4l2_pipeline.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/media-bus-format.h>
#include <linux/media.h>
#include <linux/v4l2-subdev.h>
#include <linux/videodev2.h>
#include <log/log.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <system/camera_metadata.h>
#include <unistd.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace s6cam {

namespace {

// Hardware FIMC-IS ISP (exynos7-fimc-is.ko) V4L2 custom controls on /dev/video40 & /dev/video41
constexpr uint32_t kCidIspAfState   = 0x00982904U;  // RO volatile: firmware AF state (0..7)
constexpr uint32_t kCidIspFpsMin    = 0x00982905U;  // RW: AE min FPS (1..30)
constexpr uint32_t kCidIspFpsMax    = 0x00982906U;  // RW: AE max FPS (1..30)
constexpr uint32_t kCidIspExposure  = 0x00982907U;  // RO volatile: reported exposure (us)
constexpr uint32_t kCidIspIso       = 0x00982908U;  // RO volatile: reported ISO

// Standard V4L2 camera controls used by exynos7-fimc-is.ko (numeric fallbacks for older headers)
constexpr uint32_t kCidExposureAuto     = 0x009a0901U;  // V4L2_CID_EXPOSURE_AUTO (0=AUTO, 1=MANUAL)
constexpr uint32_t kCidExposureUs       = 0x00980911U;  // V4L2_CID_EXPOSURE (14..100000 us)
constexpr uint32_t kCidIsoAuto          = 0x009a0918U;  // V4L2_CID_ISO_SENSITIVITY_AUTO (0=MANUAL, 1=AUTO)
constexpr uint32_t kCidIsoValue         = 0x009e0903U;  // V4L2_CID_ANALOGUE_GAIN (100..1600 ISO)
constexpr uint32_t kCidAwbAuto          = 0x0098090cU;  // V4L2_CID_AUTO_WHITE_BALANCE (0/1)
constexpr uint32_t kCidWbTemp           = 0x0098091aU;  // V4L2_CID_WHITE_BALANCE_TEMPERATURE (2300..10000 K)
constexpr uint32_t kCidAeBias           = 0x009a0913U;  // V4L2_CID_AUTO_EXPOSURE_BIAS (menu 0..8)
constexpr uint32_t kCidFocusAbsolute    = 0x009a090aU;  // V4L2_CID_FOCUS_ABSOLUTE (0..1000)
constexpr uint32_t kCidFocusAuto        = 0x009a090cU;  // V4L2_CID_FOCUS_AUTO (0/1)
constexpr uint32_t kCidAutoFocusStart   = 0x009a091cU;  // V4L2_CID_AUTO_FOCUS_START
constexpr uint32_t kCidAutoFocusStop    = 0x009a091dU;  // V4L2_CID_AUTO_FOCUS_STOP
constexpr uint32_t kCidAutoFocusStatus  = 0x009a091eU;  // V4L2_CID_AUTO_FOCUS_STATUS

bool writeOisSysfs(const char* val) {
    int fd = open("/sys/class/camera/ois/ois_power", O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    ssize_t len = static_cast<ssize_t>(std::strlen(val));
    ssize_t n = write(fd, val, len);
    close(fd);
    return n == len;
}

int xioctl(int fd, unsigned long req, void* arg) {
    int r;
    do {
        r = ioctl(fd, req, arg);
    } while (r == -1 && errno == EINTR);
    return r;
}

std::unordered_map<uint64_t, std::string> scanDevNodesByPrefix(const char* prefix) {
    std::unordered_map<uint64_t, std::string> result;
    DIR* dir = opendir("/dev");
    if (!dir) return result;
    const size_t plen = std::strlen(prefix);
    struct dirent* ent;
    while ((ent = readdir(dir)) != nullptr) {
        if (std::strncmp(ent->d_name, prefix, plen) != 0) continue;
        std::string full = std::string("/dev/") + ent->d_name;
        struct stat st{};
        if (stat(full.c_str(), &st) == 0 && S_ISCHR(st.st_mode)) {
            uint64_t key = (static_cast<uint64_t>(major(st.st_rdev)) << 32) | minor(st.st_rdev);
            result.emplace(key, full);
        }
    }
    closedir(dir);
    return result;
}

inline uint64_t devKey(uint32_t maj, uint32_t min) {
    return (static_cast<uint64_t>(maj) << 32) | min;
}

void probeIspMaxSize(const std::string& videoPath, int32_t* outMaxW, int32_t* outMaxH) {
    int fd = open(videoPath.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) return;

    struct v4l2_frmsizeenum fse{};
    fse.index = 0;
    fse.pixel_format = V4L2_PIX_FMT_NV12;
    if (xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &fse) == 0) {
        if (fse.type == V4L2_FRMSIZE_TYPE_STEPWISE &&
            fse.stepwise.max_width >= 352 && fse.stepwise.max_height >= 192) {
            *outMaxW = static_cast<int32_t>(fse.stepwise.max_width);
            *outMaxH = static_cast<int32_t>(fse.stepwise.max_height);
        } else if (fse.type == V4L2_FRMSIZE_TYPE_DISCRETE &&
                   fse.discrete.width >= 352 && fse.discrete.height >= 192) {
            *outMaxW = static_cast<int32_t>(fse.discrete.width);
            *outMaxH = static_cast<int32_t>(fse.discrete.height);
        }
    }
    close(fd);
}

bool inspectMediaDevice(const std::string& mediaPath,
                        const std::unordered_map<uint64_t, std::string>& videoNodes,
                        const std::unordered_map<uint64_t, std::string>& subdevNodes,
                        V4l2DeviceNodes* out) {
    int mfd = open(mediaPath.c_str(), O_RDWR | O_CLOEXEC);
    if (mfd < 0) return false;

    struct media_device_info minfo{};
    if (xioctl(mfd, MEDIA_IOC_DEVICE_INFO, &minfo) < 0) {
        close(mfd);
        return false;
    }

    V4l2DeviceNodes n{};
    n.mediaDev = mediaPath;
    bool foundSensor = false;
    bool foundCsis = false;
    bool foundRawVideo = false;
    bool foundIspVideo = false;
    std::string ispDev;
    uint32_t ispEntId = 0;

    uint32_t eid = 0;
    while (true) {
        struct media_entity_desc ent{};
        ent.id = eid | MEDIA_ENT_ID_FLAG_NEXT;
        if (xioctl(mfd, MEDIA_IOC_ENUM_ENTITIES, &ent) < 0) break;
        eid = ent.id;

        uint64_t dk = devKey(ent.dev.major, ent.dev.minor);
        if (std::strncmp(ent.name, "s5c73c2", 7) == 0) {
            auto it = subdevNodes.find(dk);
            if (it != subdevNodes.end()) {
                n.sensorSubdev = it->second;
                n.sensorName = ent.name;
                n.sensorEntityId = ent.id;
                n.isFront = false;
                n.cameraId = 0;
                n.pattern = BayerPattern::GRBG;
                n.mbusCode = MEDIA_BUS_FMT_SGRBG10_1X10;
                n.v4l2PixFmt = V4L2_PIX_FMT_SGRBG10;
                n.sensorPreviewWidth = 2664;
                n.sensorPreviewHeight = 1500;
                n.previewWidth = 2664;
                n.previewHeight = 1500;
                n.fullWidth = 5328;
                n.fullHeight = 3000;
                foundSensor = true;
            }
        } else if (std::strncmp(ent.name, "s5k4e6", 6) == 0) {
            auto it = subdevNodes.find(dk);
            if (it != subdevNodes.end()) {
                n.sensorSubdev = it->second;
                n.sensorName = ent.name;
                n.sensorEntityId = ent.id;
                n.isFront = true;
                n.cameraId = 1;
                n.pattern = BayerPattern::GRBG;
                n.mbusCode = MEDIA_BUS_FMT_SGRBG10_1X10;
                n.v4l2PixFmt = V4L2_PIX_FMT_SGRBG10;
                n.sensorPreviewWidth = 2608;
                n.sensorPreviewHeight = 1960;
                n.previewWidth = 2608;
                n.previewHeight = 1960;
                n.fullWidth = 2608;
                n.fullHeight = 1960;
                foundSensor = true;
            }
        } else if (std::strstr(ent.name, ".csis") != nullptr) {
            auto it = subdevNodes.find(dk);
            if (it != subdevNodes.end()) {
                n.csisSubdev = it->second;
                n.csisEntityId = ent.id;
                foundCsis = true;
            }
        } else if (std::strstr(ent.name, "exynos7-is-scp") != nullptr ||
                   std::strstr(ent.name, "is-scp") != nullptr) {
            auto it = videoNodes.find(dk);
            if (it != videoNodes.end()) {
                ispDev = it->second;
                ispEntId = ent.id;
                foundIspVideo = true;
            }
        } else if (std::strstr(ent.name, ".fimc-lite") != nullptr) {
            auto it = videoNodes.find(dk);
            if (it != videoNodes.end()) {
                n.rawVideoDev = it->second;
                n.rawVideoEntityId = ent.id;
                foundRawVideo = true;
            }
        } else if (ent.type == MEDIA_ENT_T_V4L2_SUBDEV_LENS ||
                   std::strncmp(ent.name, "ak73", 4) == 0) {
            auto it = subdevNodes.find(dk);
            if (it != subdevNodes.end()) {
                n.lensSubdev = it->second;
                n.lensEntityId = ent.id;
            }
        }
    }

    close(mfd);
    if (!foundSensor || !foundCsis || (!foundIspVideo && !foundRawVideo)) {
        return false;
    }

    if (foundIspVideo && access(ispDev.c_str(), R_OK | W_OK) == 0) {
        n.hasHwIsp = true;
        n.videoDev = ispDev;
        n.videoEntityId = ispEntId;
        n.v4l2PixFmt = V4L2_PIX_FMT_NV12;
        n.ispMaxWidth = 1920;
        n.ispMaxHeight = 1080;
        probeIspMaxSize(ispDev, &n.ispMaxWidth, &n.ispMaxHeight);
        if (n.isFront) {
            n.previewWidth = std::min<int32_t>(1440, n.ispMaxWidth) & ~15;
            n.previewHeight = std::min<int32_t>(1080, n.ispMaxHeight) & ~1;
        } else {
            n.previewWidth = std::min<int32_t>(1920, n.ispMaxWidth) & ~15;
            n.previewHeight = std::min<int32_t>(1080, n.ispMaxHeight) & ~1;
        }
    } else {
        n.hasHwIsp = false;
        n.videoDev = n.rawVideoDev;
        n.videoEntityId = n.rawVideoEntityId;
    }

    *out = n;
    return true;
}

}  // namespace

std::vector<V4l2DeviceNodes> discoverV4l2Cameras() {
    auto videoNodes = scanDevNodesByPrefix("video");
    auto subdevNodes = scanDevNodesByPrefix("v4l-subdev");

    // Pick up standalone lens subdevs even if not yet linked to a specific media graph
    std::string fallbackLens;
    for (int i = 0; i < 16; ++i) {
        std::string sp = "/dev/v4l-subdev" + std::to_string(i);
        int fd = open(sp.c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0) continue;
        struct v4l2_control c{};
        c.id = V4L2_CID_FOCUS_ABSOLUTE;
        if (xioctl(fd, VIDIOC_G_CTRL, &c) == 0) {
            fallbackLens = sp;
            close(fd);
            break;
        }
        close(fd);
    }

    std::vector<V4l2DeviceNodes> found;
    for (int i = 0; i < 8; ++i) {
        std::string mp = "/dev/media" + std::to_string(i);
        if (access(mp.c_str(), R_OK | W_OK) != 0) continue;
        V4l2DeviceNodes n;
        if (inspectMediaDevice(mp, videoNodes, subdevNodes, &n)) {
            if (!n.isFront && n.lensSubdev.empty() && !fallbackLens.empty()) {
                n.lensSubdev = fallbackLens;
            }
            ALOGI("Discovered camera %d (%s, hwIsp=%d max=%dx%d): media=%s sensor=%s(id=%u) "
                  "csis=%s(id=%u) video=%s(id=%u) raw=%s(id=%u) lens=%s",
                  n.cameraId, n.sensorName.c_str(), n.hasHwIsp ? 1 : 0,
                  n.ispMaxWidth, n.ispMaxHeight, n.mediaDev.c_str(),
                  n.sensorSubdev.c_str(), n.sensorEntityId,
                  n.csisSubdev.c_str(), n.csisEntityId,
                  n.videoDev.c_str(), n.videoEntityId,
                  n.rawVideoDev.empty() ? "none" : n.rawVideoDev.c_str(), n.rawVideoEntityId,
                  n.lensSubdev.empty() ? "none" : n.lensSubdev.c_str());
            found.push_back(n);
        }
    }

    std::sort(found.begin(), found.end(),
              [](const V4l2DeviceNodes& a, const V4l2DeviceNodes& b) {
                  return a.cameraId < b.cameraId;
              });
    return found;
}

V4l2Pipeline::V4l2Pipeline(const V4l2DeviceNodes& nodes) : nodes_(nodes) {}

V4l2Pipeline::~V4l2Pipeline() {
    closeNodes();
}

bool V4l2Pipeline::openNodes() {
    if (videoFd_ >= 0) return true;

    mediaFd_ = open(nodes_.mediaDev.c_str(), O_RDWR | O_CLOEXEC);
    sensorFd_ = open(nodes_.sensorSubdev.c_str(), O_RDWR | O_CLOEXEC);
    csisFd_ = open(nodes_.csisSubdev.c_str(), O_RDWR | O_CLOEXEC);
    videoFd_ = open(nodes_.videoDev.c_str(), O_RDWR | O_CLOEXEC);

    if (mediaFd_ < 0 || sensorFd_ < 0 || csisFd_ < 0 || videoFd_ < 0) {
        ALOGE("openNodes failed cam%d (media=%d sensor=%d csis=%d video=%d): %s",
              nodes_.cameraId, mediaFd_, sensorFd_, csisFd_, videoFd_, strerror(errno));
        closeNodes();
        return false;
    }

    if (!nodes_.hasHwIsp && !nodes_.lensSubdev.empty()) {
        lensFd_ = open(nodes_.lensSubdev.c_str(), O_RDWR | O_CLOEXEC);
        if (lensFd_ < 0) {
            ALOGW("Optional lens subdev %s open failed: %s", nodes_.lensSubdev.c_str(), strerror(errno));
        }
    }

    enableMediaLinks();
    lastExpo_ = -1;
    lastAgain_ = -1;
    lastDgain_ = -1;
    lastIspEvIdx_ = -100;
    lastIspAeManual_ = -1;
    lastIspManualExpUs_ = -1;
    lastIspIsoAuto_ = -1;
    lastIspManualIso_ = -1;
    lastIspAwbAuto_ = -1;
    lastIspWbTemp_ = -1;
    lastIspFocusAuto_ = -1;
    lastIspManualFocus_ = -1;
    lastIspAfTrigger_ = 0;
    return true;
}

void V4l2Pipeline::closeNodes() {
    if (!nodes_.isFront && oisActive_) {
        writeOisSysfs("0");
        oisActive_ = false;
    }
    stopStream();
    disableMediaLinks();
    auto closeFd = [](int& fd) {
        if (fd >= 0) {
            close(fd);
            fd = -1;
        }
    };
    closeFd(lensFd_);
    closeFd(videoFd_);
    closeFd(csisFd_);
    closeFd(sensorFd_);
    closeFd(mediaFd_);
}

bool V4l2Pipeline::setPipelineLinks(bool enable) {
    if (mediaFd_ < 0) return false;
    auto isActiveEntity = [&](uint32_t id) {
        return id != 0 && (id == nodes_.sensorEntityId ||
                           id == nodes_.csisEntityId ||
                           id == nodes_.videoEntityId ||
                           id == nodes_.lensEntityId);
    };
    auto isGraphEntity = [&](uint32_t id) {
        return isActiveEntity(id) || (nodes_.hasHwIsp && id != 0 && id == nodes_.rawVideoEntityId);
    };

    uint32_t eid = 0;
    while (true) {
        struct media_entity_desc ent{};
        ent.id = eid | MEDIA_ENT_ID_FLAG_NEXT;
        if (xioctl(mediaFd_, MEDIA_IOC_ENUM_ENTITIES, &ent) < 0) break;
        eid = ent.id;
        if (ent.links == 0 || !isGraphEntity(ent.id)) continue;

        std::vector<struct media_link_desc> links(ent.links);
        std::vector<struct media_pad_desc> pads(ent.pads);
        struct media_links_enum le{};
        le.entity = ent.id;
        le.pads = ent.pads ? pads.data() : nullptr;
        le.links = links.data();
        if (xioctl(mediaFd_, MEDIA_IOC_ENUM_LINKS, &le) < 0) continue;

        for (auto link : links) {
            if (link.flags & MEDIA_LNK_FL_IMMUTABLE) continue;
            if (!isGraphEntity(link.source.entity) || !isGraphEntity(link.sink.entity)) continue;

            // In HW ISP mode, keep the raw fimc-lite link disabled so OTF feeds FIMC-IS cleanly.
            const bool isRawSinkLink =
                nodes_.hasHwIsp && nodes_.rawVideoEntityId != 0 &&
                (link.sink.entity == nodes_.rawVideoEntityId || link.source.entity == nodes_.rawVideoEntityId);
            const bool wantEnabled = enable && !isRawSinkLink;
            const bool isEnabled = (link.flags & MEDIA_LNK_FL_ENABLED) != 0;

            if (wantEnabled && !isEnabled) {
                link.flags |= MEDIA_LNK_FL_ENABLED;
                if (xioctl(mediaFd_, MEDIA_IOC_SETUP_LINK, &link) < 0) {
                    ALOGW("MEDIA_IOC_SETUP_LINK(enable %u->%u) failed: %s",
                          link.source.entity, link.sink.entity, strerror(errno));
                }
            } else if (!wantEnabled && isEnabled) {
                link.flags &= ~MEDIA_LNK_FL_ENABLED;
                if (xioctl(mediaFd_, MEDIA_IOC_SETUP_LINK, &link) < 0) {
                    ALOGW("MEDIA_IOC_SETUP_LINK(disable %u->%u) failed: %s",
                          link.source.entity, link.sink.entity, strerror(errno));
                }
            }
        }
    }
    return true;
}

bool V4l2Pipeline::enableMediaLinks() {
    return setPipelineLinks(true);
}

bool V4l2Pipeline::disableMediaLinks() {
    return setPipelineLinks(false);
}

bool V4l2Pipeline::setSubdevPadFormat(int fd, uint32_t pad, int32_t width, int32_t height,
                                      uint32_t code, uint32_t* outAppliedCode) {
    struct v4l2_subdev_format sfmt{};
    sfmt.which = V4L2_SUBDEV_FORMAT_ACTIVE;
    sfmt.pad = pad;
    sfmt.format.width = static_cast<uint32_t>(width);
    sfmt.format.height = static_cast<uint32_t>(height);
    sfmt.format.code = code;
    sfmt.format.field = V4L2_FIELD_NONE;
    if (xioctl(fd, VIDIOC_SUBDEV_S_FMT, &sfmt) < 0) {
        ALOGE("VIDIOC_SUBDEV_S_FMT(fd=%d pad=%u %dx%d code=0x%x) failed: %s",
              fd, pad, width, height, code, strerror(errno));
        return false;
    }
    if (outAppliedCode) {
        *outAppliedCode = sfmt.format.code;
    }
    return true;
}

bool V4l2Pipeline::startStream(int32_t width, int32_t height, uint32_t reqBufCount) {
    if (videoFd_ < 0 && !openNodes()) return false;

    int32_t reqW = width;
    int32_t reqH = height;
    if (nodes_.hasHwIsp) {
        reqW = std::clamp<int32_t>((reqW + 15) & ~15, 352, nodes_.ispMaxWidth & ~15);
        reqH = std::clamp<int32_t>((reqH + 1) & ~1, 192, nodes_.ispMaxHeight & ~1);
        if (reqBufCount < 4) reqBufCount = 4;  // Match scp_shots_ahead=3 + 1 userspace buffer
    }

    if (streaming_ && curW_ == reqW && curH_ == reqH) return true;

    stopStream();
    enableMediaLinks();

    int32_t sensorW = nodes_.hasHwIsp ? nodes_.sensorPreviewWidth : reqW;
    int32_t sensorH = nodes_.hasHwIsp ? nodes_.sensorPreviewHeight : reqH;
    if (nodes_.hasHwIsp && !nodes_.isFront &&
        (reqW > nodes_.sensorPreviewWidth || reqH > nodes_.sensorPreviewHeight)) {
        sensorW = nodes_.fullWidth;
        sensorH = nodes_.fullHeight;
    }

    uint32_t appliedCode = nodes_.mbusCode;
    if (!setSubdevPadFormat(sensorFd_, 0, sensorW, sensorH, nodes_.mbusCode, &appliedCode)) return false;
    if (!setSubdevPadFormat(csisFd_, 0, sensorW, sensorH, appliedCode)) return false;
    if (!setSubdevPadFormat(csisFd_, 1, sensorW, sensorH, appliedCode)) return false;

    struct v4l2_format vfmt{};
    vfmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    vfmt.fmt.pix.width = static_cast<uint32_t>(reqW);
    vfmt.fmt.pix.height = static_cast<uint32_t>(reqH);
    vfmt.fmt.pix.pixelformat = nodes_.v4l2PixFmt;
    vfmt.fmt.pix.field = V4L2_FIELD_NONE;
    if (xioctl(videoFd_, VIDIOC_S_FMT, &vfmt) < 0) {
        ALOGE("VIDIOC_S_FMT(%dx%d fourcc=0x%x) failed: %s",
              reqW, reqH, nodes_.v4l2PixFmt, strerror(errno));
        return false;
    }

    curW_ = static_cast<int32_t>(vfmt.fmt.pix.width);
    curH_ = static_cast<int32_t>(vfmt.fmt.pix.height);
    curPixFmt_ = vfmt.fmt.pix.pixelformat;
    curStrideBytes_ = static_cast<int32_t>(vfmt.fmt.pix.bytesperline);
    if (nodes_.hasHwIsp) {
        if (curStrideBytes_ < curW_) curStrideBytes_ = curW_;
        // Allow hardware AE to ramp smoothly between 15 fps (low light) and 30 fps (daylight)
        setCtrl(videoFd_, kCidIspFpsMin, 15);
        setCtrl(videoFd_, kCidIspFpsMax, 30);
    } else {
        if (curStrideBytes_ < curW_ * 2) curStrideBytes_ = curW_ * 2;
    }

    struct v4l2_requestbuffers req{};
    req.count = reqBufCount;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    if (xioctl(videoFd_, VIDIOC_REQBUFS, &req) < 0 || req.count == 0) {
        ALOGE("VIDIOC_REQBUFS(count=%u %dx%d) failed: %s", reqBufCount, curW_, curH_, strerror(errno));
        return false;
    }

    buffers_.resize(req.count);
    for (uint32_t i = 0; i < req.count; ++i) {
        struct v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (xioctl(videoFd_, VIDIOC_QUERYBUF, &buf) < 0) {
            ALOGE("VIDIOC_QUERYBUF[%u] failed: %s", i, strerror(errno));
            stopStream();
            return false;
        }
        void* p = mmap(nullptr, buf.length, PROT_READ | PROT_WRITE, MAP_SHARED, videoFd_, buf.m.offset);
        if (p == MAP_FAILED) {
            ALOGE("mmap[%u] len=%u failed: %s", i, buf.length, strerror(errno));
            stopStream();
            return false;
        }
        buffers_[i] = {p, buf.length};
    }

    for (uint32_t i = 0; i < req.count; ++i) {
        struct v4l2_buffer buf{};
        buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        buf.memory = V4L2_MEMORY_MMAP;
        buf.index = i;
        if (xioctl(videoFd_, VIDIOC_QBUF, &buf) < 0) {
            ALOGE("VIDIOC_QBUF[%u] failed: %s", i, strerror(errno));
            stopStream();
            return false;
        }
    }

    int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    if (xioctl(videoFd_, VIDIOC_STREAMON, &type) < 0) {
        ALOGE("VIDIOC_STREAMON(hwIsp=%d %dx%d) failed: %s",
              nodes_.hasHwIsp ? 1 : 0, curW_, curH_, strerror(errno));
        stopStream();
        return false;
    }

    streaming_ = true;
    lastExpo_ = -1;
    lastAgain_ = -1;
    lastDgain_ = -1;
    lastIspEvIdx_ = -100;
    lastIspAeManual_ = -1;
    lastIspManualExpUs_ = -1;
    lastIspIsoAuto_ = -1;
    lastIspManualIso_ = -1;
    lastIspAwbAuto_ = -1;
    lastIspWbTemp_ = -1;
    lastIspFocusAuto_ = -1;
    lastIspManualFocus_ = -1;
    lastIspAfTrigger_ = 0;
    if (!nodes_.isFront && !nodes_.hasHwIsp && !oisActive_) {
        oisActive_ = writeOisSysfs("1");
    }
    ALOGI("Started stream cam%d hwIsp=%d %dx%d fourcc=0x%x stride=%d bufs=%u (sensor %dx%d)",
          nodes_.cameraId, nodes_.hasHwIsp ? 1 : 0, curW_, curH_, curPixFmt_,
          curStrideBytes_, req.count, sensorW, sensorH);
    return true;
}

void V4l2Pipeline::stopStream() {
    if (videoFd_ < 0) return;

    if (streaming_) {
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(videoFd_, VIDIOC_STREAMOFF, &type) < 0) {
            ALOGW("VIDIOC_STREAMOFF failed: %s", strerror(errno));
        }
        streaming_ = false;
    }

    for (auto& b : buffers_) {
        if (b.ptr && b.ptr != MAP_FAILED) {
            munmap(b.ptr, b.length);
        }
    }
    buffers_.clear();

    struct v4l2_requestbuffers req{};
    req.count = 0;
    req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    req.memory = V4L2_MEMORY_MMAP;
    xioctl(videoFd_, VIDIOC_REQBUFS, &req);
}

bool V4l2Pipeline::queryCtrl(int fd, uint32_t cid, int64_t* minV, int64_t* maxV,
                             int64_t* defV, int64_t* curV) {
    if (fd < 0) return false;
    struct v4l2_query_ext_ctrl qec{};
    qec.id = cid;
    if (xioctl(fd, VIDIOC_QUERY_EXT_CTRL, &qec) < 0) return false;
    if (minV) *minV = qec.minimum;
    if (maxV) *maxV = qec.maximum;
    if (defV) *defV = qec.default_value;
    if (curV) {
        struct v4l2_ext_control ec{};
        ec.id = cid;
        struct v4l2_ext_controls ecs{};
        ecs.count = 1;
        ecs.controls = &ec;
        if (xioctl(fd, VIDIOC_G_EXT_CTRLS, &ecs) == 0) {
            *curV = (qec.type == V4L2_CTRL_TYPE_INTEGER64) ? ec.value64 : ec.value;
        } else {
            *curV = qec.default_value;
        }
    }
    return true;
}

bool V4l2Pipeline::getCtrl(int fd, uint32_t cid, int32_t* outVal) {
    if (fd < 0 || !outVal) return false;
    struct v4l2_control c{};
    c.id = cid;
    if (xioctl(fd, VIDIOC_G_CTRL, &c) < 0) return false;
    *outVal = c.value;
    return true;
}

bool V4l2Pipeline::setCtrl(int fd, uint32_t cid, int32_t val) {
    if (fd < 0) return false;
    struct v4l2_control c{};
    c.id = cid;
    c.value = val;
    return xioctl(fd, VIDIOC_S_CTRL, &c) == 0;
}

SensorCtrlLimits V4l2Pipeline::querySensorLimits() {
    SensorCtrlLimits lim{};
    if (nodes_.hasHwIsp) return lim;
    int64_t minV = 0, maxV = 0, defV = 0;
    if (queryCtrl(sensorFd_, V4L2_CID_EXPOSURE, &minV, &maxV, &defV, nullptr)) {
        lim.expoMin = static_cast<int32_t>(minV);
        lim.expoMax = static_cast<int32_t>(maxV);
        lim.expoDef = static_cast<int32_t>(defV);
    }
    if (queryCtrl(sensorFd_, V4L2_CID_ANALOGUE_GAIN, &minV, &maxV, &defV, nullptr)) {
        lim.againMin = static_cast<int32_t>(minV);
        lim.againMax = static_cast<int32_t>(maxV);
        lim.againDef = static_cast<int32_t>(defV);
    }
    if (queryCtrl(sensorFd_, V4L2_CID_DIGITAL_GAIN, &minV, &maxV, &defV, nullptr)) {
        lim.dgainMin = static_cast<int32_t>(minV);
        lim.dgainMax = static_cast<int32_t>(maxV);
        lim.dgainDef = static_cast<int32_t>(defV);
    }

    int64_t pixRate = 0, hblank = 0;
    if (queryCtrl(sensorFd_, V4L2_CID_PIXEL_RATE, nullptr, nullptr, nullptr, &pixRate) && pixRate > 0) {
        queryCtrl(sensorFd_, V4L2_CID_HBLANK, nullptr, nullptr, nullptr, &hblank);
        double linePixels = static_cast<double>(std::max(1, curW_) + std::max<int64_t>(0, hblank));
        lim.lineDurationNs = (linePixels * 1e9) / static_cast<double>(pixRate);
    }
    return lim;
}

void V4l2Pipeline::applyExposureGain(int32_t exposureLines, int32_t again, int32_t dgain) {
    if (nodes_.hasHwIsp || sensorFd_ < 0) return;
    if (exposureLines != lastExpo_) {
        if (setCtrl(sensorFd_, V4L2_CID_EXPOSURE, exposureLines)) lastExpo_ = exposureLines;
    }
    if (again != lastAgain_) {
        if (setCtrl(sensorFd_, V4L2_CID_ANALOGUE_GAIN, again)) lastAgain_ = again;
    }
    if (dgain != lastDgain_) {
        if (setCtrl(sensorFd_, V4L2_CID_DIGITAL_GAIN, dgain)) lastDgain_ = dgain;
    }
}

void V4l2Pipeline::applyIspControls(const IspRequestParams& p, bool hasAf) {
    if (!nodes_.hasHwIsp || videoFd_ < 0) return;

    // 1. Exposure compensation (-6..+6 in 1/3 EV -> driver 9-entry menu 0..8 for -2.0..+2.0 EV)
    const int32_t evIdx = std::clamp<int32_t>(4 + static_cast<int32_t>(std::lround(p.aeExposureComp * 2.0 / 3.0)), 0, 8);
    if (evIdx != lastIspEvIdx_) {
        if (setCtrl(videoFd_, kCidAeBias, evIdx)) lastIspEvIdx_ = evIdx;
    }

    // 2. Manual vs Auto Exposure & ISO
    const bool manualAe = (p.aeMode == ANDROID_CONTROL_AE_MODE_OFF || p.controlMode == ANDROID_CONTROL_MODE_OFF);
    const int32_t aeModeVal = manualAe ? 1 : 0;  // 0=V4L2_EXPOSURE_AUTO, 1=V4L2_EXPOSURE_MANUAL
    if (aeModeVal != lastIspAeManual_) {
        if (setCtrl(videoFd_, kCidExposureAuto, aeModeVal)) lastIspAeManual_ = aeModeVal;
    }
    const int32_t isoAutoVal = manualAe ? 0 : 1;  // 1=AUTO, 0=MANUAL
    if (isoAutoVal != lastIspIsoAuto_) {
        if (setCtrl(videoFd_, kCidIsoAuto, isoAutoVal)) lastIspIsoAuto_ = isoAutoVal;
    }
    if (manualAe) {
        const int32_t expUs = std::clamp<int32_t>(static_cast<int32_t>(p.manualExposureNs / 1000LL), 14, 100000);
        if (expUs != lastIspManualExpUs_) {
            if (setCtrl(videoFd_, kCidExposureUs, expUs)) lastIspManualExpUs_ = expUs;
        }
        const int32_t iso = std::clamp<int32_t>(p.manualSensitivity, 100, 1600);
        if (iso != lastIspManualIso_) {
            if (setCtrl(videoFd_, kCidIsoValue, iso)) lastIspManualIso_ = iso;
        }
    }

    // 3. White balance (Auto vs preset Kelvin temperature)
    const bool awbAuto = (p.awbMode == ANDROID_CONTROL_AWB_MODE_AUTO);
    const int32_t awbVal = awbAuto ? 1 : 0;
    if (awbVal != lastIspAwbAuto_) {
        if (setCtrl(videoFd_, kCidAwbAuto, awbVal)) lastIspAwbAuto_ = awbVal;
    }
    if (!awbAuto) {
        int32_t kelvin = 5500;
        switch (p.awbMode) {
            case ANDROID_CONTROL_AWB_MODE_INCANDESCENT:    kelvin = 2800; break;
            case ANDROID_CONTROL_AWB_MODE_FLUORESCENT:     kelvin = 4200; break;
            case ANDROID_CONTROL_AWB_MODE_DAYLIGHT:        kelvin = 5500; break;
            case ANDROID_CONTROL_AWB_MODE_CLOUDY_DAYLIGHT: kelvin = 6800; break;
            default:                                       kelvin = 5500; break;
        }
        if (kelvin != lastIspWbTemp_) {
            if (setCtrl(videoFd_, kCidWbTemp, kelvin)) lastIspWbTemp_ = kelvin;
        }
    }

    // 4. Hardware FIMC-IS Autofocus (CAF + tap-to-focus single shot + manual focus)
    if (hasAf) {
        const bool isCaf = (p.afMode == ANDROID_CONTROL_AF_MODE_CONTINUOUS_PICTURE ||
                            p.afMode == ANDROID_CONTROL_AF_MODE_CONTINUOUS_VIDEO);
        const int32_t focusAutoVal = isCaf ? 1 : 0;
        if (focusAutoVal != lastIspFocusAuto_) {
            if (setCtrl(videoFd_, kCidFocusAuto, focusAutoVal)) lastIspFocusAuto_ = focusAutoVal;
        }
        if (p.afMode == ANDROID_CONTROL_AF_MODE_OFF) {
            const int32_t fPos = std::clamp<int32_t>(
                static_cast<int32_t>(std::lround((p.focusDistance / 10.0f) * 1000.0f)), 0, 1000);
            if (fPos != lastIspManualFocus_) {
                if (setCtrl(videoFd_, kCidFocusAbsolute, fPos)) lastIspManualFocus_ = fPos;
            }
        }
        if (p.afTrigger == ANDROID_CONTROL_AF_TRIGGER_START &&
            lastIspAfTrigger_ != ANDROID_CONTROL_AF_TRIGGER_START) {
            setCtrl(videoFd_, kCidAutoFocusStart, 1);
        } else if (p.afTrigger == ANDROID_CONTROL_AF_TRIGGER_CANCEL &&
                   lastIspAfTrigger_ != ANDROID_CONTROL_AF_TRIGGER_CANCEL) {
            setCtrl(videoFd_, kCidAutoFocusStop, 1);
        }
        lastIspAfTrigger_ = p.afTrigger;
    }
}

bool V4l2Pipeline::readIspTelemetry(IspTelemetry* out) {
    if (!nodes_.hasHwIsp || videoFd_ < 0 || !out) return false;
    *out = IspTelemetry{};

    int32_t expUs = 0;
    if (getCtrl(videoFd_, kCidIspExposure, &expUs) && expUs > 0) {
        out->exposureNs = static_cast<int64_t>(expUs) * 1000LL;
    }
    int32_t iso = 0;
    if (getCtrl(videoFd_, kCidIspIso, &iso) && iso > 0) {
        out->iso = iso;
    }
    int32_t afSt = 0;
    if (getCtrl(videoFd_, kCidAutoFocusStatus, &afSt)) {
        out->afStatus = static_cast<uint32_t>(afSt);
    }
    int32_t afRaw = 0;
    if (getCtrl(videoFd_, kCidIspAfState, &afRaw)) {
        out->afStateRaw = afRaw;
    }
    out->valid = true;
    return true;
}

bool V4l2Pipeline::setFocusPos(int32_t focusPos) {
    if (nodes_.hasHwIsp) return setCtrl(videoFd_, kCidFocusAbsolute, std::clamp(focusPos, 0, 1000));
    if (lensFd_ < 0) return false;
    if (!setCtrl(lensFd_, V4L2_CID_FOCUS_ABSOLUTE, focusPos)) {
        ALOGW("setFocusPos(%d) ioctl failed: %s", focusPos, strerror(errno));
        return false;
    }
    return true;
}

bool V4l2Pipeline::getFocusRange(int32_t* minVal, int32_t* maxVal) {
    if (nodes_.hasHwIsp) {
        if (minVal) *minVal = 0;
        if (maxVal) *maxVal = 1000;
        return !nodes_.isFront;
    }
    if (lensFd_ < 0) return false;
    int64_t lo = 0, hi = 0;
    if (!queryCtrl(lensFd_, V4L2_CID_FOCUS_ABSOLUTE, &lo, &hi, nullptr, nullptr)) return false;
    if (minVal) *minVal = static_cast<int32_t>(lo);
    if (maxVal) *maxVal = static_cast<int32_t>(hi);
    return true;
}

bool V4l2Pipeline::dequeueFrame(RawFrameView* outFrame, int timeoutMs, bool dropStale) {
    if (!streaming_ || videoFd_ < 0 || !outFrame) return false;

    struct pollfd pfd{};
    pfd.fd = videoFd_;
    pfd.events = POLLIN;
    int pr = poll(&pfd, 1, timeoutMs);
    if (pr <= 0) {
        ALOGE("poll(videoFd=%d) %s", videoFd_, pr == 0 ? "timed out" : strerror(errno));
        return false;
    }

    struct v4l2_buffer buf{};
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    if (xioctl(videoFd_, VIDIOC_DQBUF, &buf) < 0) {
        ALOGE("VIDIOC_DQBUF failed: %s", strerror(errno));
        return false;
    }
    if (buf.index >= buffers_.size()) return false;

    // Drain any newer ready buffers so preview shows minimal real-world latency
    if (dropStale) {
        for (int drained = 0; drained < 8; ++drained) {
            struct pollfd npfd{};
            npfd.fd = videoFd_;
            npfd.events = POLLIN;
            if (poll(&npfd, 1, 0) <= 0 || !(npfd.revents & POLLIN)) break;

            struct v4l2_buffer nbuf{};
            nbuf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            nbuf.memory = V4L2_MEMORY_MMAP;
            if (xioctl(videoFd_, VIDIOC_DQBUF, &nbuf) < 0) break;
            if (nbuf.index < buffers_.size()) {
                requeueFrame(buf.index);
                buf = nbuf;
            } else {
                requeueFrame(nbuf.index);
                break;
            }
        }
    }

    outFrame->isYuv = nodes_.hasHwIsp;
    outFrame->pixFmt = curPixFmt_;
    if (nodes_.hasHwIsp) {
        outFrame->yuvData = static_cast<const uint8_t*>(buffers_[buf.index].ptr);
        outFrame->data = nullptr;
    } else {
        outFrame->data = static_cast<const uint16_t*>(buffers_[buf.index].ptr);
        outFrame->yuvData = nullptr;
    }
    outFrame->width = curW_;
    outFrame->height = curH_;
    outFrame->strideBytes = curStrideBytes_;
    outFrame->bufferIndex = buf.index;
    outFrame->timestampNs = static_cast<int64_t>(buf.timestamp.tv_sec) * 1000000000LL +
                            static_cast<int64_t>(buf.timestamp.tv_usec) * 1000LL;
    return true;
}

bool V4l2Pipeline::requeueFrame(uint32_t bufferIndex) {
    if (videoFd_ < 0 || bufferIndex >= buffers_.size()) return false;
    struct v4l2_buffer buf{};
    buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
    buf.memory = V4L2_MEMORY_MMAP;
    buf.index = bufferIndex;
    if (xioctl(videoFd_, VIDIOC_QBUF, &buf) < 0) {
        ALOGE("requeue VIDIOC_QBUF[%u] failed: %s", bufferIndex, strerror(errno));
        return false;
    }
    return true;
}

}  // namespace s6cam
