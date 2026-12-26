#include "dingqi/raster.hpp"

#include <QCoreApplication>

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
void check(bool value, const char *message) {
  if (!value) {
    throw std::runtime_error(message);
  }
}

template <typename Exception, typename F> void expect_throw(F operation) {
  try {
    operation();
  } catch (const Exception &) {
    return;
  }
  throw std::runtime_error("expected exception");
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication application(argc, argv);
  try {
    QImage source(2, 2, QImage::Format_RGB32);
    source.setPixelColor(0, 0, Qt::black);
    source.setPixelColor(1, 0, QColor(128, 128, 128));
    source.setPixelColor(0, 1, Qt::white);
    source.setPixelColor(1, 1, QColor(64, 64, 64));

    dingqi::RasterOptions options;
    options.pixel_pitch_mm = 0.25;
    options.exposure_ms = 25;
    options.max_power = 100;
    const auto job = dingqi::make_raster_job(source, options);
    check(job.grayscale.format() == QImage::Format_Grayscale8,
          "source not converted to grayscale");
    check(job.grayscale.size() == source.size(), "raster size changed");
    check(job.grayscale.pixelColor(0, 0).red() == 0 &&
              job.grayscale.pixelColor(0, 1).red() == 255,
          "grayscale values incorrect");
    check(job.power_preview.pixelColor(0, 0).red() == 0 &&
              job.power_preview.pixelColor(0, 1).red() == 255,
          "power preview does not reflect laser power");
    check(std::abs(job.width_mm - 0.5) < 1e-9 &&
              std::abs(job.height_mm - 0.5) < 1e-9,
          "physical dimensions incorrect");
    check(job.gcode.startsWith("; Dingqi dot-raster") &&
              job.gcode.contains("G17\nG21\nG90\nG94\nG54\nM5\n") &&
              job.gcode.contains("M3 S100\nG4 P0.025\nM5\n") &&
              job.gcode.contains("M3 S50\n") && job.gcode.endsWith("M5\n"),
          "generated G-code does not encode exposure and power safely");
    check(!job.gcode.contains("G0 X0.000 Y0.250"),
          "white pixel unexpectedly burns");

    options.gamma = 2.0;
    const auto gamma_adjusted = dingqi::make_raster_job(source, options);
    const int gamma_gray = gamma_adjusted.grayscale.pixelColor(1, 0).red();
    check(gamma_gray > 175 && gamma_gray < 190,
          "gamma setting did not adjust grayscale");
    options.gamma = 1.0;
    options.brightness = 50;
    const auto brightened = dingqi::make_raster_job(source, options);
    check(brightened.grayscale.pixelColor(1, 0).red() == 255,
          "brightness setting did not adjust grayscale");
    options.brightness = 0;
    options.contrast = -100;
    const auto flattened = dingqi::make_raster_job(source, options);
    check(flattened.grayscale.pixelColor(0, 0).red() == 128 &&
              flattened.grayscale.pixelColor(0, 1).red() == 128,
          "contrast setting did not adjust grayscale");
    options.contrast = 0;

    options.max_power = 0;
    const auto safe_default = dingqi::make_raster_job(source, options);
    check(safe_default.power_preview.pixelColor(0, 0).red() == 255 &&
              !safe_default.gcode.contains("M3 S"),
          "zero-power setting produced active laser output");

    QImage scaled(4, 2, QImage::Format_RGB32);
    scaled.fill(Qt::black);
    options.max_power = 100;
    options.max_width = 2;
    const auto smaller = dingqi::make_raster_job(scaled, options);
    check(smaller.grayscale.size() == QSize(2, 1),
          "maximum width did not preserve aspect ratio");

    for (const auto mode :
         {dingqi::DitherMode::ordered, dingqi::DitherMode::floyd_steinberg}) {
      options.max_width = 128;
      options.dither = mode;
      const auto dithered = dingqi::make_raster_job(source, options);
      for (int y = 0; y < dithered.grayscale.height(); ++y) {
        for (int x = 0; x < dithered.grayscale.width(); ++x) {
          const int value = dithered.grayscale.pixelColor(x, y).red();
          check(value == 0 || value == 255,
                "dither mode did not produce monochrome image");
        }
      }
    }

    options.dither = dingqi::DitherMode::none;
    options.max_width = 300;
    QImage too_large(300, 200, QImage::Format_Grayscale8);
    too_large.fill(0);
    expect_throw<std::invalid_argument>(
        [&] { dingqi::make_raster_job(too_large, options); });
    options.max_width = 0;
    expect_throw<std::invalid_argument>(
        [&] { dingqi::make_raster_job(source, options); });
    expect_throw<std::invalid_argument>(
        [] { dingqi::make_raster_job(QImage(), dingqi::RasterOptions{}); });
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
