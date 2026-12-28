#include "dingqi/grbl.hpp"

#include <QSerialPort>
#include <QString>

#include <algorithm>
#include <climits>
#include <stdexcept>

namespace dingqi {
namespace {

using Clock = std::chrono::steady_clock;

int remaining_ms(Clock::time_point deadline) {
  const auto remaining = deadline - Clock::now();
  if (remaining <= Clock::duration::zero()) {
    throw std::runtime_error("serial timeout");
  }
  const auto ms =
      std::chrono::ceil<std::chrono::milliseconds>(remaining).count();
  return static_cast<int>(std::min<long long>(ms, INT_MAX));
}

[[noreturn]] void fail(const QSerialPort &port, const char *operation) {
  throw std::runtime_error(std::string(operation) + ": " +
                           port.errorString().toStdString());
}

Clock::time_point deadline_after(std::chrono::milliseconds timeout) {
  if (timeout <= std::chrono::milliseconds::zero() ||
      timeout > std::chrono::hours(24)) {
    throw std::invalid_argument("timeout must be between 0 and 24 hours");
  }
  return Clock::now() + timeout;
}

} // namespace

Grbl::Grbl(const std::string &device)
    : port_(std::make_unique<QSerialPort>(QString::fromStdString(device))) {
  if (!port_->setBaudRate(QSerialPort::Baud115200) ||
      !port_->setDataBits(QSerialPort::Data8) ||
      !port_->setParity(QSerialPort::NoParity) ||
      !port_->setStopBits(QSerialPort::OneStop) ||
      !port_->setFlowControl(QSerialPort::NoFlowControl) ||
      !port_->open(QIODevice::ReadWrite)) {
    fail(*port_, "open or configure serial device");
  }
}

Grbl::~Grbl() = default;

void Grbl::write_all(std::string_view data, Clock::time_point deadline) {
  while (!data.empty()) {
    remaining_ms(deadline);
    const auto count =
        port_->write(data.data(), static_cast<qint64>(data.size()));
    if (count <= 0) {
      fail(*port_, "write serial device");
    }
    data.remove_prefix(static_cast<std::size_t>(count));
  }
  while (port_->bytesToWrite() > 0) {
    if (!port_->waitForBytesWritten(remaining_ms(deadline))) {
      fail(*port_, "write serial device");
    }
  }
}

std::string Grbl::read_line(Clock::time_point deadline) {
  constexpr std::size_t max_line = 4096;
  for (;;) {
    const auto end = input_.find('\n');
    if (end != std::string::npos) {
      if (end > max_line) {
        throw std::runtime_error("serial response too long");
      }
      std::string line = input_.substr(0, end);
      input_.erase(0, end + 1);
      if (!line.empty() && line.back() == '\r') {
        line.pop_back();
      }
      return line;
    }
    if (input_.size() > max_line) {
      throw std::runtime_error("serial response too long");
    }
    if (port_->bytesAvailable() == 0 &&
        !port_->waitForReadyRead(remaining_ms(deadline))) {
      fail(*port_, "read serial device");
    }
    const auto bytes = port_->read(256);
    if (bytes.isEmpty()) {
      fail(*port_, "read serial device");
    }
    input_.append(bytes.constData(), static_cast<std::size_t>(bytes.size()));
  }
}

void Grbl::reset(std::chrono::milliseconds timeout) {
  const auto deadline = deadline_after(timeout);
  synchronized_ = false;
  input_.clear();
  if (!port_->clear(QSerialPort::Input)) {
    fail(*port_, "flush serial input");
  }
  const char reset_byte = '\x18';
  write_all(std::string_view(&reset_byte, 1), deadline);
  std::size_t received = 0;
  for (;;) {
    const auto message = read_line(deadline);
    received += message.size() + 1;
    if (received > 65536) {
      throw std::runtime_error("too much serial response data");
    }
    if (message.rfind("Grbl 1.1", 0) == 0) {
      synchronized_ = true;
      return;
    }
  }
}

Response Grbl::command(std::string_view line,
                       std::chrono::milliseconds timeout) {
  if (!synchronized_) {
    throw std::logic_error("GRBL session is not synchronized");
  }
  if (line.empty() || line.size() > 79 ||
      std::any_of(line.begin(), line.end(), [](unsigned char ch) {
        return (ch < 32 && ch != '\t') || ch > 126 || ch == '?' || ch == '!' ||
               ch == '~';
      })) {
    throw std::invalid_argument("invalid GRBL command line");
  }
  const auto deadline = deadline_after(timeout);
  try {
    std::string outgoing(line);
    outgoing += '\n';
    write_all(outgoing, deadline);
    Response response{Response::Status::ok, {}};
    std::size_t received = 0;
    for (;;) {
      auto message = read_line(deadline);
      received += message.size() + 1;
      if (received > 65536) {
        throw std::runtime_error("too much serial response data");
      }
      if (message.empty()) {
        continue;
      }
      response.messages.push_back(message);
      if (message == "ok") {
        return response;
      }
      if (message.rfind("error:", 0) == 0) {
        response.status = Response::Status::error;
        return response;
      }
      if (message.rfind("ALARM:", 0) == 0) {
        synchronized_ = false;
        response.status = Response::Status::alarm;
        return response;
      }
      if (message.rfind("Grbl ", 0) == 0) {
        synchronized_ = false;
        response.status = Response::Status::reset;
        return response;
      }
    }
  } catch (...) {
    synchronized_ = false;
    throw;
  }
}

void Grbl::realtime(char command, std::chrono::milliseconds timeout) {
  if (command != '?' && command != '!' && command != '~') {
    throw std::invalid_argument("invalid GRBL real-time command");
  }
  const auto deadline = deadline_after(timeout);
  try {
    write_all(std::string_view(&command, 1), deadline);
  } catch (...) {
    synchronized_ = false;
    throw;
  }
}

} // namespace dingqi
