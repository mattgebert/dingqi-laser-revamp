#include "dingqi/flash.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>

#include <chrono>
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

void write_file(const QString &path, const QByteArray &contents) {
  QFile file(path);
  check(file.open(QIODevice::WriteOnly), "cannot create fixture");
  check(file.write(contents) == contents.size(), "cannot write fixture");
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc > 1) {
    const auto args = app.arguments().mid(1);
    QFile capture(QString::fromUtf8(qgetenv("DINGQI_TEST_CAPTURE")));
    if (!capture.open(QIODevice::WriteOnly)) {
      return 10;
    }
    capture.write(args.join('\n').toUtf8());
    QFile image("firmware.hex");
    if (!image.open(QIODevice::ReadOnly) ||
        image.readAll() != ":00000001FF\n") {
      return 11;
    }
    const QByteArray mode = qgetenv("DINGQI_TEST_MODE");
    if (mode == "timeout") {
      QThread::sleep(5);
    }
    std::cout << "mock avrdude diagnostics";
    return mode == "fail" ? 7 : 0;
  }

  try {
    QTemporaryDir temp;
    check(temp.isValid(), "cannot create temp directory");
    const auto image = temp.filePath("file name.hex");
    const auto capture = temp.filePath("args.txt");
    write_file(image, ":00000001FF\n");
    qputenv("DINGQI_TEST_CAPTURE", capture.toUtf8());
    dingqi::FlashOptions options;
    options.avrdude = QCoreApplication::applicationFilePath().toStdString();
    options.firmware = image.toStdString();
    options.port = "COM23;not-a-shell-command";
    options.timeout = std::chrono::seconds(3);
    expect_throw<std::invalid_argument>([&] { dingqi::flash_nano(options); });
    options.bootloader = dingqi::NanoBootloader::standard;
    auto result = dingqi::flash_nano(options);
    check(result.success && result.exit_code == 0 &&
              result.output == "mock avrdude diagnostics",
          "successful flash result incorrect");
    QFile captured(capture);
    check(captured.open(QIODevice::ReadOnly), "missing mock invocation");
    check(captured.readAll() == "-p\natmega328p\n-c\narduino\n-P\n"
                                "COM23;not-a-shell-command\n-b\n115200\n-U\n"
                                "flash:w:firmware.hex:i",
          "invalid AVRDUDE arguments");
    captured.close();
    options.bootloader = dingqi::NanoBootloader::old;
    qputenv("DINGQI_TEST_MODE", "fail");
    result = dingqi::flash_nano(options);
    check(!result.success && result.exit_code == 7 &&
              result.output == "mock avrdude diagnostics",
          "AVRDUDE failure not reported");
    check(captured.open(QIODevice::ReadOnly), "missing old profile invocation");
    check(captured.readAll().contains("\n-b\n57600\n-U\n"),
          "old bootloader baud incorrect");
    captured.close();
    qputenv("DINGQI_TEST_MODE", "");
    options.avrdude = ("./" + QDir::current().relativeFilePath(
                                  QCoreApplication::applicationFilePath()))
                          .toStdString();
    result = dingqi::flash_nano(options);
    check(result.success, "relative AVRDUDE executable path failed");
    options.port = "-V";
    expect_throw<std::invalid_argument>([&] { dingqi::flash_nano(options); });
    options.port = "COM1";
    options.firmware = temp.filePath("missing.hex").toStdString();
    expect_throw<std::invalid_argument>([&] { dingqi::flash_nano(options); });
    options.firmware = image.toStdString();
    options.bootloader = static_cast<dingqi::NanoBootloader>(99);
    expect_throw<std::invalid_argument>([&] { dingqi::flash_nano(options); });
    options.bootloader = dingqi::NanoBootloader::standard;
    qputenv("DINGQI_TEST_MODE", "timeout");
    options.timeout = std::chrono::milliseconds(100);
    expect_throw<std::runtime_error>([&] { dingqi::flash_nano(options); });
    options.avrdude = temp.filePath("missing-avrdude").toStdString();
    options.timeout = std::chrono::seconds(1);
    expect_throw<std::runtime_error>([&] { dingqi::flash_nano(options); });
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
