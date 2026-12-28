#include "dingqi/flash.hpp"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QTemporaryDir>

#include <climits>
#include <stdexcept>

namespace dingqi {

FlashResult flash_nano(const FlashOptions &options) {
  if (options.port.empty() || options.port.front() == '-' ||
      options.port.find('\0') != std::string::npos ||
      options.firmware.empty() || options.avrdude.empty() ||
      options.avrdude.find('\0') != std::string::npos ||
      options.firmware.find('\0') != std::string::npos ||
      options.timeout <= std::chrono::milliseconds::zero() ||
      options.timeout.count() > INT_MAX) {
    throw std::invalid_argument("invalid flashing options");
  }
  int baud = 0;
  switch (options.bootloader) {
  case NanoBootloader::standard:
    baud = 115200;
    break;
  case NanoBootloader::old:
    baud = 57600;
    break;
  case NanoBootloader::unspecified:
  default:
    throw std::invalid_argument("unknown Nano bootloader");
  }

  const QString image = QString::fromStdString(options.firmware);
  const QFileInfo info(image);
  if (!info.isFile() || !info.isReadable() ||
      info.suffix().compare("hex", Qt::CaseInsensitive) != 0 ||
      info.size() <= 0 || info.size() > 1024 * 1024) {
    throw std::invalid_argument(
        "firmware must be a readable, nonempty .hex file");
  }
  QTemporaryDir temporary;
  if (!temporary.isValid() ||
      !QFile::copy(image, temporary.filePath("firmware.hex"))) {
    throw std::runtime_error("could not prepare temporary firmware image");
  }

  QProcess process;
  QString executable = QString::fromStdString(options.avrdude);
  if (executable.contains('/') || executable.contains('\\')) {
    executable = QFileInfo(executable).absoluteFilePath();
  }
  process.setWorkingDirectory(temporary.path());
  process.setProcessChannelMode(QProcess::MergedChannels);
  QElapsedTimer elapsed;
  elapsed.start();
  process.start(executable,
                {"-p", "atmega328p", "-c", "arduino", "-P",
                 QString::fromStdString(options.port), "-b",
                 QString::number(baud), "-U", "flash:w:firmware.hex:i"});
  const int timeout = static_cast<int>(options.timeout.count());
  if (!process.waitForStarted(timeout)) {
    throw std::runtime_error("could not start AVRDUDE: " +
                             process.errorString().toStdString());
  }
  const qint64 remaining = timeout - elapsed.elapsed();
  if (remaining <= 0 || !process.waitForFinished(static_cast<int>(remaining))) {
    process.kill();
    process.waitForFinished();
    throw std::runtime_error(
        "AVRDUDE timed out or failed: " + process.errorString().toStdString() +
        "\n" + process.readAll().toStdString());
  }
  return {process.exitStatus() == QProcess::NormalExit &&
              process.exitCode() == 0,
          process.exitCode(), process.readAll().toStdString()};
}

} // namespace dingqi
