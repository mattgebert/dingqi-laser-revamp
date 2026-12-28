#include "dingqi/raster.hpp"

#include <QColor>
#include <QLocale>
#include <QTextStream>

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace dingqi {
namespace {

constexpr qint64 max_pixels = 50000;
constexpr std::array<std::array<int, 8>, 8> bayer{{
    {{0, 48, 12, 60, 3, 51, 15, 63}},
    {{32, 16, 44, 28, 35, 19, 47, 31}},
    {{8, 56, 4, 52, 11, 59, 7, 55}},
    {{40, 24, 36, 20, 43, 27, 39, 23}},
    {{2, 50, 14, 62, 1, 49, 13, 61}},
    {{34, 18, 46, 30, 33, 17, 45, 29}},
    {{10, 58, 6, 54, 9, 57, 5, 53}},
    {{42, 26, 38, 22, 41, 25, 37, 21}},
}};

void validate(const QImage &source, const RasterOptions &options) {
  if (source.isNull()) {
    throw std::invalid_argument("no image is loaded");
  }
  if (options.max_width < 1 || options.max_width > 10000 ||
      options.pixel_pitch_mm < 0.01 || options.pixel_pitch_mm > 100.0 ||
      options.exposure_ms < 1 || options.exposure_ms > 10000 ||
      options.max_power < 0 || options.max_power > 1000 ||
      !std::isfinite(options.gamma) || options.gamma < 0.1 ||
      options.gamma > 4.0 || options.brightness < -100 ||
      options.brightness > 100 || options.contrast < -100 ||
      options.contrast > 100) {
    throw std::invalid_argument("raster settings are outside safe ranges");
  }
  switch (options.dither) {
  case DitherMode::none:
  case DitherMode::ordered:
  case DitherMode::floyd_steinberg:
    break;
  default:
    throw std::invalid_argument("unknown dithering mode");
  }
}

QImage resize_source(const QImage &source, int max_width) {
  if (source.width() <= max_width) {
    return source;
  }
  return source.scaledToWidth(max_width, Qt::SmoothTransformation);
}

QImage process(const QImage &source, const RasterOptions &options) {
  QImage gray = resize_source(source, options.max_width)
                    .convertToFormat(QImage::Format_Grayscale8);
  for (int y = 0; y < gray.height(); ++y) {
    auto *line = gray.scanLine(y);
    for (int x = 0; x < gray.width(); ++x) {
      double value = line[x] / 255.0;
      value = (value - 0.5) * (1.0 + options.contrast / 100.0) + 0.5 +
              options.brightness / 100.0;
      value = std::clamp(value, 0.0, 1.0);
      value = std::pow(value, 1.0 / options.gamma);
      line[x] = static_cast<uchar>(std::lround(value * 255.0));
    }
  }

  if (options.dither == DitherMode::ordered) {
    for (int y = 0; y < gray.height(); ++y) {
      auto *line = gray.scanLine(y);
      for (int x = 0; x < gray.width(); ++x) {
        const int threshold = bayer[static_cast<std::size_t>(y % 8)]
                                   [static_cast<std::size_t>(x % 8)] *
                                  4 +
                              2;
        line[x] = line[x] > threshold ? 255 : 0;
      }
    }
  } else if (options.dither == DitherMode::floyd_steinberg) {
    const int width = gray.width();
    std::vector<double> errors(static_cast<std::size_t>(width + 2), 0.0);
    std::vector<double> next_errors(errors.size(), 0.0);
    for (int y = 0; y < gray.height(); ++y) {
      auto *line = gray.scanLine(y);
      const bool reverse = (y % 2) != 0;
      for (int step = 0; step < width; ++step) {
        const int x = reverse ? width - 1 - step : step;
        const auto index = static_cast<std::size_t>(x + 1);
        const double old_value =
            std::clamp(line[x] + errors[index], 0.0, 255.0);
        const double new_value = old_value < 128.0 ? 0.0 : 255.0;
        line[x] = static_cast<uchar>(new_value);
        const double error = old_value - new_value;
        errors[static_cast<std::size_t>(static_cast<int>(index) +
                                        (reverse ? -1 : 1))] +=
            error * 7.0 / 16.0;
        next_errors[static_cast<std::size_t>(static_cast<int>(index) +
                                             (reverse ? 1 : -1))] +=
            error * 3.0 / 16.0;
        next_errors[index] += error * 5.0 / 16.0;
        next_errors[static_cast<std::size_t>(
            static_cast<int>(index) + (reverse ? -1 : 1))] += error / 16.0;
      }
      errors.swap(next_errors);
      std::fill(next_errors.begin(), next_errors.end(), 0.0);
    }
  }
  return gray;
}

} // namespace

RasterJob make_raster_job(const QImage &source, const RasterOptions &options) {
  validate(source, options);
  QImage gray = process(source, options);
  const qint64 pixel_count = static_cast<qint64>(gray.width()) * gray.height();
  if (pixel_count > max_pixels) {
    throw std::invalid_argument(
        "processed image exceeds 50000 pixels; reduce maximum width");
  }
  const int output_width = gray.width();
  const int output_height = gray.height();

  QImage preview(gray.size(), QImage::Format_Grayscale8);
  QTextStream stream;
  QString code;
  stream.setString(&code);
  stream.setLocale(QLocale::c());
  stream.setRealNumberNotation(QTextStream::FixedNotation);
  stream.setRealNumberPrecision(3);
  stream
      << "; Dingqi dot-raster job; verify machine origin and laser settings\n"
      << "; Exposure: " << options.exposure_ms
      << " ms per engraved pixel; power range: 0-" << options.max_power
      << "\nG17\nG21\nG90\nG94\nG54\nM5\n";
  const double dwell_seconds = options.exposure_ms / 1000.0;
  for (int y = 0; y < gray.height(); ++y) {
    const auto *line = gray.constScanLine(y);
    auto *preview_line = preview.scanLine(y);
    for (int x = 0; x < gray.width(); ++x) {
      const int power = static_cast<int>(
          std::lround((255 - line[x]) * options.max_power / 255.0));
      preview_line[x] = static_cast<uchar>(
          255 - power * 255 / std::max(1, options.max_power));
      if (power == 0) {
        continue;
      }
      const double x_mm = x * options.pixel_pitch_mm;
      const double y_mm = y * options.pixel_pitch_mm;
      stream << "G0 X" << x_mm << " Y" << y_mm << "\n"
             << "M3 S" << power << "\n"
             << "G4 P" << dwell_seconds << "\n"
             << "M5\n";
    }
  }
  stream << "M5\n";
  stream.flush();
  return {std::move(gray), std::move(preview), std::move(code),
          output_width * options.pixel_pitch_mm,
          output_height * options.pixel_pitch_mm};
}

} // namespace dingqi
