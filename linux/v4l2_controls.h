#ifndef CAMERA_DESKTOP_V4L2_CONTROLS_H_
#define CAMERA_DESKTOP_V4L2_CONTROLS_H_

#include <string>

// Zoom, focus, exposure and torch control through V4L2 controls. Every call
// opens |device_path| on its own file descriptor, so no state is shared with
// the GStreamer pipeline that streams from the same node. A device that lacks
// a control (or is not a /dev/video* node, e.g. a PipeWire camera) reports it
// as unsupported instead of failing.
namespace v4l2_controls {

struct Capabilities {
  bool zoom = false;
  bool focus_auto = false;       // Can switch autofocus on/off.
  bool exposure_mode = false;    // Can switch auto exposure on/off.
  bool exposure_offset = false;  // Has an exposure compensation (EV) control.
  bool torch = false;
  double min_zoom = 1.0;
  double max_zoom = 1.0;
  double min_ev = 0.0;
  double max_ev = 0.0;
  double ev_step = 0.0;
};

Capabilities Query(const std::string& device_path);

// Each setter returns false when the control is missing or the ioctl fails.
// Zoom is a ratio in [min_zoom, max_zoom]; |applied| receives the value the
// hardware actually took.
bool SetZoom(const std::string& device_path, double zoom, double* applied);
bool SetAutoFocus(const std::string& device_path, bool enabled);
// Disabling auto exposure keeps the exposure time currently in use.
bool SetAutoExposure(const std::string& device_path, bool enabled);
bool SetExposureOffset(const std::string& device_path, double ev,
                       double* applied);
bool SetTorch(const std::string& device_path, bool on);

}  // namespace v4l2_controls

#endif  // CAMERA_DESKTOP_V4L2_CONTROLS_H_
