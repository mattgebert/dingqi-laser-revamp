#pragma once

#include <chrono>
#include <string>

namespace dingqi {

/// Bootloader variants for a classic ATmega328P Nano.
enum class NanoBootloader { unspecified, standard, old };

/// An explicit request to flash an already-built Intel HEX firmware image.
struct FlashOptions {
  std::string port;
  std::string firmware;
  std::string avrdude = "avrdude";
  NanoBootloader bootloader = NanoBootloader::unspecified;
  std::chrono::milliseconds timeout = std::chrono::minutes(2);
};

/// AVRDUDE's process outcome and diagnostic output.
struct FlashResult {
  bool success;
  int exit_code;
  std::string output;
};

/// Run AVRDUDE to program and verify the flash of an ATmega328P Nano.
///
/// The caller must verify the image, board, bootloader, and pin mapping, close
/// other serial sessions, and physically disconnect the laser beforehand.
/// This function does not compile GRBL, configure pins, or verify its origin.
/// It blocks until completion or timeout. Failure may leave incomplete
/// firmware. Invalid arguments or process failures throw; an AVRDUDE nonzero
/// exit is returned with its output and must be treated as a failed flash.
FlashResult flash_nano(const FlashOptions &options);

} // namespace dingqi
