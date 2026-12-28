#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class QSerialPort;

namespace dingqi {

/// The terminal response to one GRBL command, including earlier messages.
struct Response {
  enum class Status { ok, error, alarm, reset };
  Status status;
  std::vector<std::string> messages;
};

/// A single-owner, synchronous GRBL 1.1 serial session on Linux or Windows.
///
/// Call reset() after the controller has finished booting, before sending
/// commands. Calls are not thread-safe. No motion, reset, or laser command is
/// sent automatically. Create a QCoreApplication (or QApplication) before
/// constructing a session, and use it only in its owning Qt-managed thread.
class Grbl {
public:
  /// Open a serial device at 115200 baud, 8N1, without flow control.
  explicit Grbl(const std::string &device);
  ~Grbl();

  Grbl(const Grbl &) = delete;
  Grbl &operator=(const Grbl &) = delete;
  Grbl(Grbl &&) = delete;
  Grbl &operator=(Grbl &&) = delete;

  /// Explicitly soft-reset GRBL and wait for its startup banner.
  ///
  /// This interrupts motion and invalidates the controller's position. Wait
  /// for any automatic reset on serial open to finish before calling.
  void reset(std::chrono::milliseconds timeout);

  /// Send one line and wait for its ok, error, or alarm response.
  ///
  /// The deadline covers both writing and reading. A timeout, I/O failure,
  /// malformed response, or alarm invalidates the session for further lines:
  /// the controller must be reset and synchronized before opening a new one.
  /// Earlier asynchronous messages are returned in order with the response.
  Response command(std::string_view line, std::chrono::milliseconds timeout);

  /// Send GRBL's real-time status ('?'), feed hold ('!'), or resume ('~').
  /// This remains available after a command timeout if the port still works.
  void realtime(char command, std::chrono::milliseconds timeout);

private:
  std::unique_ptr<QSerialPort> port_;
  bool synchronized_ = false;
  std::string input_;

  using Clock = std::chrono::steady_clock;
  void write_all(std::string_view data, Clock::time_point deadline);
  std::string read_line(Clock::time_point deadline);
};

} // namespace dingqi
