#include "dingqi/flash.hpp"

#include <QCoreApplication>

#include <exception>
#include <iostream>
#include <string>

int main(int argc, char **argv) {
  QCoreApplication application(argc, argv);
  if (argc != 4 && argc != 5) {
    std::cerr << "Usage: dingqi-flash <port> <firmware.hex> <standard|old> "
                 "[avrdude-path]\n";
    return 2;
  }
  const std::string variant = argv[3];
  if (variant != "standard" && variant != "old") {
    std::cerr << "Bootloader must be standard or old.\n";
    return 2;
  }
  dingqi::FlashOptions options;
  options.port = argv[1];
  options.firmware = argv[2];
  options.bootloader = variant == "old" ? dingqi::NanoBootloader::old
                                        : dingqi::NanoBootloader::standard;
  if (argc == 5) {
    options.avrdude = argv[4];
  }
  std::cout << "This will overwrite the ATmega328P application firmware.\n"
            << "Port: " << options.port << "\nImage: " << options.firmware
            << "\nBootloader: " << variant
            << "\nDisconnect the laser, verify firmware and pin mapping, and "
               "close other serial sessions.\n"
               "Type FLASH to proceed: "
            << std::flush;
  std::string confirmation;
  if (!std::getline(std::cin, confirmation) || confirmation != "FLASH") {
    std::cerr << "Cancelled; firmware was not flashed.\n";
    return 1;
  }
  try {
    const auto result = dingqi::flash_nano(options);
    std::cout << result.output;
    if (!result.success) {
      std::cerr << "AVRDUDE failed with exit code " << result.exit_code
                << ". Firmware may be incomplete.\n";
      return 1;
    }
    std::cout << "Firmware written and verified by AVRDUDE. Validate the board "
                 "and settings before reconnecting the laser.\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << "\nFirmware may be incomplete.\n";
    return 1;
  }
}
