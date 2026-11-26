#include "v4l2_controls.h"

#include <fcntl.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cmath>
#include <utility>
#include <vector>

namespace v4l2_controls {
namespace {

// Zoom controls without a positive minimum have no natural "1x" reference, so
// their range is mapped linearly onto 1x..kLinearMaxZoom.
constexpr double kLinearMaxZoom = 4.0;

class Device {
 public:
  explicit Device(const std::string& path) {
    if (path.rfind("/dev/", 0) == 0) fd_ = open(path.c_str(), O_RDWR | O_NONBLOCK);
  }
  ~Device() {
    if (fd_ >= 0) close(fd_);
  }
  Device(const Device&) = delete;
  Device& operator=(const Device&) = delete;

  bool ok() const { return fd_ >= 0; }

  int Ioctl(unsigned long request, void* arg) const {
    int r;
    do {
      r = ioctl(fd_, request, arg);
    } while (r == -1 && errno == EINTR);
    return r;
  }

  bool Query(uint32_t id, v4l2_queryctrl* q) const {
    *q = {};
    q->id = id;
    if (Ioctl(VIDIOC_QUERYCTRL, q) != 0) return false;
    return !(q->flags & (V4L2_CTRL_FLAG_DISABLED | V4L2_CTRL_FLAG_INACTIVE |
                         V4L2_CTRL_FLAG_READ_ONLY));
  }

  bool Get(uint32_t id, int32_t* value) const {
    v4l2_control c = {};
    c.id = id;
    if (Ioctl(VIDIOC_G_CTRL, &c) != 0) return false;
    *value = c.value;
    return true;
  }

  bool Set(uint32_t id, int32_t value) const {
    v4l2_control c = {};
    c.id = id;
    c.value = value;
    return Ioctl(VIDIOC_S_CTRL, &c) == 0;
  }

 private:
  int fd_ = -1;
};

// Exposure compensation is an integer menu whose items are EV * 1000.
struct EvItem {
  int index;
  double ev;
};

std::vector<EvItem> EvItems(const Device& dev, const v4l2_queryctrl& q) {
  std::vector<EvItem> items;
  if (q.type != V4L2_CTRL_TYPE_INTEGER_MENU) return items;
  for (int i = q.minimum; i <= q.maximum; i += std::max<int>(1, q.step)) {
    v4l2_querymenu m = {};
    m.id = q.id;
    m.index = i;
    if (dev.Ioctl(VIDIOC_QUERYMENU, &m) == 0) {
      items.push_back({i, static_cast<double>(m.value) / 1000.0});
    }
  }
  std::sort(items.begin(), items.end(),
            [](const EvItem& a, const EvItem& b) { return a.ev < b.ev; });
  return items;
}

double ZoomFromRaw(const v4l2_queryctrl& q, int32_t raw) {
  if (q.minimum > 0) return static_cast<double>(raw) / q.minimum;
  const double span = static_cast<double>(q.maximum) - q.minimum;
  if (span <= 0) return 1.0;
  return 1.0 + (raw - q.minimum) / span * (kLinearMaxZoom - 1.0);
}

int32_t ZoomToRaw(const v4l2_queryctrl& q, double zoom) {
  double raw;
  if (q.minimum > 0) {
    raw = zoom * q.minimum;
  } else {
    const double span = static_cast<double>(q.maximum) - q.minimum;
    raw = q.minimum + (zoom - 1.0) / (kLinearMaxZoom - 1.0) * span;
  }
  raw = std::min<double>(q.maximum, std::max<double>(q.minimum, raw));
  if (q.step > 1) {
    raw = q.minimum + std::round((raw - q.minimum) / q.step) * q.step;
    raw = std::min<double>(q.maximum, raw);
  }
  return static_cast<int32_t>(std::lround(raw));
}

bool HasMenuItem(const Device& dev, uint32_t id, int index) {
  v4l2_querymenu m = {};
  m.id = id;
  m.index = index;
  return dev.Ioctl(VIDIOC_QUERYMENU, &m) == 0;
}

}  // namespace

Capabilities Query(const std::string& device_path) {
  Capabilities caps;
  Device dev(device_path);
  if (!dev.ok()) return caps;

  v4l2_queryctrl q;
  if (dev.Query(V4L2_CID_ZOOM_ABSOLUTE, &q) && q.maximum > q.minimum) {
    caps.zoom = true;
    caps.min_zoom = 1.0;
    caps.max_zoom = ZoomFromRaw(q, q.maximum) / ZoomFromRaw(q, q.minimum);
  }
  caps.focus_auto = dev.Query(V4L2_CID_FOCUS_AUTO, &q);
  caps.exposure_mode = dev.Query(V4L2_CID_EXPOSURE_AUTO, &q);
  if (dev.Query(V4L2_CID_AUTO_EXPOSURE_BIAS, &q)) {
    auto items = EvItems(dev, q);
    if (items.size() > 1) {
      caps.exposure_offset = true;
      caps.min_ev = items.front().ev;
      caps.max_ev = items.back().ev;
      caps.ev_step = caps.max_ev - caps.min_ev;
      for (size_t i = 1; i < items.size(); i++) {
        caps.ev_step = std::min(caps.ev_step, items[i].ev - items[i - 1].ev);
      }
    }
  }
  caps.torch = dev.Query(V4L2_CID_FLASH_LED_MODE, &q);
  return caps;
}

bool SetZoom(const std::string& device_path, double zoom, double* applied) {
  Device dev(device_path);
  v4l2_queryctrl q;
  if (!dev.ok() || !dev.Query(V4L2_CID_ZOOM_ABSOLUTE, &q)) return false;
  const int32_t raw = ZoomToRaw(q, zoom);
  if (!dev.Set(V4L2_CID_ZOOM_ABSOLUTE, raw)) return false;
  if (applied) {
    *applied = ZoomFromRaw(q, raw) /
               (q.minimum > 0 ? ZoomFromRaw(q, q.minimum) : 1.0);
  }
  return true;
}

bool SetAutoFocus(const std::string& device_path, bool enabled) {
  Device dev(device_path);
  v4l2_queryctrl q;
  if (!dev.ok() || !dev.Query(V4L2_CID_FOCUS_AUTO, &q)) return false;
  return dev.Set(V4L2_CID_FOCUS_AUTO, enabled ? 1 : 0);
}

bool SetAutoExposure(const std::string& device_path, bool enabled) {
  Device dev(device_path);
  v4l2_queryctrl q;
  if (!dev.ok() || !dev.Query(V4L2_CID_EXPOSURE_AUTO, &q)) return false;

  if (enabled) {
    // Prefer aperture priority (what UVC webcams call "auto"); fall back to
    // full auto.
    if (HasMenuItem(dev, V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_APERTURE_PRIORITY) &&
        dev.Set(V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_APERTURE_PRIORITY)) {
      return true;
    }
    return dev.Set(V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_AUTO);
  }

  // Lock: remember the exposure time the auto mode settled on and re-apply it
  // once manual mode is active, otherwise some drivers jump to a default.
  int32_t current = 0;
  const bool have_current = dev.Get(V4L2_CID_EXPOSURE_ABSOLUTE, &current);
  if (!dev.Set(V4L2_CID_EXPOSURE_AUTO, V4L2_EXPOSURE_MANUAL)) return false;
  if (have_current) dev.Set(V4L2_CID_EXPOSURE_ABSOLUTE, current);
  return true;
}

bool SetExposureOffset(const std::string& device_path, double ev,
                       double* applied) {
  Device dev(device_path);
  v4l2_queryctrl q;
  if (!dev.ok() || !dev.Query(V4L2_CID_AUTO_EXPOSURE_BIAS, &q)) return false;
  auto items = EvItems(dev, q);
  if (items.empty()) return false;
  const EvItem* best = &items[0];
  for (const auto& item : items) {
    if (std::fabs(item.ev - ev) < std::fabs(best->ev - ev)) best = &item;
  }
  if (!dev.Set(V4L2_CID_AUTO_EXPOSURE_BIAS, best->index)) return false;
  if (applied) *applied = best->ev;
  return true;
}

bool SetTorch(const std::string& device_path, bool on) {
  Device dev(device_path);
  v4l2_queryctrl q;
  if (!dev.ok() || !dev.Query(V4L2_CID_FLASH_LED_MODE, &q)) return false;
  return dev.Set(V4L2_CID_FLASH_LED_MODE,
                 on ? V4L2_FLASH_LED_MODE_TORCH : V4L2_FLASH_LED_MODE_NONE);
}

}  // namespace v4l2_controls
