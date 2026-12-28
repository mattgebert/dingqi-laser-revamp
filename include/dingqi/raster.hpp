#pragma once

#include <QImage>
#include <QString>

namespace dingqi {

enum class DitherMode { none, ordered, floyd_steinberg };

/// Image preparation and dot-raster engraving settings.
struct RasterOptions {
  int max_width = 128;
  double pixel_pitch_mm = 0.2;
  int exposure_ms = 10;
  int max_power = 0;
  double gamma = 1.0;
  int brightness = 0;
  int contrast = 0;
  DitherMode dither = DitherMode::none;
};

/// The processed grayscale raster, power preview and exportable GRBL program.
struct RasterJob {
  QImage grayscale;
  QImage power_preview;
  QString gcode;
  double width_mm;
  double height_mm;
};

/// Convert a source image into a bounded, grayscale, dot-raster GRBL program.
///
/// Black maps to maximum power, white to zero. Exposure is implemented with
/// a G4 dwell at each non-white pixel. No machine settings, homing, or serial
/// commands are sent automatically.
RasterJob make_raster_job(const QImage &source, const RasterOptions &options);

} // namespace dingqi
