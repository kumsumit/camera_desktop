import 'package:camera/camera.dart';
import 'package:camera_desktop/camera_desktop.dart';
import 'package:camera_platform_interface/camera_platform_interface.dart';
// ignore: deprecated_member_use
import 'package:flutter/material.dart';

/// Zoom, focus, exposure and torch controls for the active camera.
///
/// Only the controls the camera reports through
/// `CameraDesktopPlugin.getControlCapabilities` are shown.
class CameraControlsPanel extends StatefulWidget {
  const CameraControlsPanel({super.key, required this.controller});

  final CameraController controller;

  @override
  State<CameraControlsPanel> createState() => _CameraControlsPanelState();
}

class _CameraControlsPanelState extends State<CameraControlsPanel> {
  Map<String, Object?>? _caps;
  double _zoom = 1.0;
  double _ev = 0.0;
  bool _autoFocus = true;
  bool _autoExposure = true;
  bool _torch = false;
  String? _error;

  @override
  void initState() {
    super.initState();
    _loadCapabilities();
  }

  Future<void> _loadCapabilities() async {
    final platform = CameraPlatform.instance;
    final caps = platform is CameraDesktopPlugin
        ? await platform.getControlCapabilities(widget.controller.cameraId)
        : <String, Object?>{};
    if (mounted) setState(() => _caps = caps);
  }

  bool _has(String key) => _caps?[key] == true;
  double _num(String key, double fallback) {
    final v = _caps?[key];
    return v is num ? v.toDouble() : fallback;
  }

  Future<void> _run(Future<void> Function() action) async {
    try {
      await action();
      if (mounted) setState(() => _error = null);
    } on CameraException catch (e) {
      if (mounted) setState(() => _error = e.description ?? e.code);
    }
  }

  @override
  Widget build(BuildContext context) {
    final caps = _caps;
    if (caps == null) return const SizedBox.shrink();

    final rows = <Widget>[
      if (_has('zoom'))
        _slider(
          icon: Icons.zoom_in,
          label: 'Zoom ${_zoom.toStringAsFixed(1)}x',
          value: _zoom,
          min: _num('minZoom', 1.0),
          max: _num('maxZoom', 1.0),
          onChanged: (v) {
            setState(() => _zoom = v);
            _run(() => widget.controller.setZoomLevel(v));
          },
        ),
      if (_has('exposureOffset'))
        _slider(
          icon: Icons.exposure,
          label: 'Exposure ${_ev.toStringAsFixed(1)} EV',
          value: _ev,
          min: _num('minExposureOffset', 0.0),
          max: _num('maxExposureOffset', 0.0),
          onChanged: (v) async {
            setState(() => _ev = v);
            await _run(() async {
              final applied = await widget.controller.setExposureOffset(v);
              if (mounted) setState(() => _ev = applied);
            });
          },
        ),
      if (_has('focusMode') || _has('exposureMode') || _has('torch'))
        Wrap(
          spacing: 8,
          children: [
            if (_has('focusMode'))
              FilterChip(
                avatar: const Icon(Icons.center_focus_strong, size: 18),
                label: Text(_autoFocus ? 'Autofocus' : 'Focus locked'),
                selected: _autoFocus,
                onSelected: (v) {
                  setState(() => _autoFocus = v);
                  _run(
                    () => widget.controller.setFocusMode(
                      v ? FocusMode.auto : FocusMode.locked,
                    ),
                  );
                },
              ),
            if (_has('exposureMode'))
              FilterChip(
                avatar: const Icon(Icons.exposure, size: 18),
                label: Text(
                  _autoExposure ? 'Auto exposure' : 'Exposure locked',
                ),
                selected: _autoExposure,
                onSelected: (v) {
                  setState(() => _autoExposure = v);
                  _run(
                    () => widget.controller.setExposureMode(
                      v ? ExposureMode.auto : ExposureMode.locked,
                    ),
                  );
                },
              ),
            if (_has('torch'))
              FilterChip(
                avatar: const Icon(Icons.flashlight_on, size: 18),
                label: const Text('Torch'),
                selected: _torch,
                onSelected: (v) {
                  setState(() => _torch = v);
                  _run(
                    () => widget.controller.setFlashMode(
                      v ? FlashMode.torch : FlashMode.off,
                    ),
                  );
                },
              ),
          ],
        ),
    ];

    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
      decoration: BoxDecoration(
        color: Colors.black54,
        borderRadius: BorderRadius.circular(12),
      ),
      child: DefaultTextStyle.merge(
        style: const TextStyle(color: Colors.white, fontSize: 13),
        child: Column(
          mainAxisSize: MainAxisSize.min,
          crossAxisAlignment: CrossAxisAlignment.start,
          children: rows.isEmpty
              ? const [
                  Text(
                    'This camera exposes no zoom, focus or exposure controls.',
                  ),
                ]
              : [
                  ...rows,
                  if (_error != null)
                    Text(
                      _error!,
                      style: const TextStyle(color: Colors.redAccent),
                    ),
                ],
        ),
      ),
    );
  }

  Widget _slider({
    required IconData icon,
    required String label,
    required double value,
    required double min,
    required double max,
    required ValueChanged<double> onChanged,
  }) {
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        Icon(icon, color: Colors.white, size: 20),
        const SizedBox(width: 8),
        SizedBox(width: 130, child: Text(label)),
        SizedBox(
          width: 220,
          child: Slider(
            value: value.clamp(min, max),
            min: min,
            max: max > min ? max : min + 1,
            onChanged: onChanged,
          ),
        ),
      ],
    );
  }
}
