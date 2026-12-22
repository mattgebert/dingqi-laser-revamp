#include "dingqi/grbl.hpp"

#include <algorithm>
#include <cerrno>
#include <climits>
#include <fcntl.h>
#include <poll.h>
#include <stdexcept>
#include <system_error>
#include <termios.h>
#include <unistd.h>

namespace dingqi {
namespace {

using Clock = std::chrono::steady_clock;

[[noreturn]] void fail(const char *operation) {
  throw std::system_error(errno, std::generic_category(), operation);
}

void wait_for(int fd, short events, Clock::time_point deadline) {
  for (;;) {
    const auto remaining = deadline - Clock::now();
    if (remaining <= Clock::duration::zero()) {
      throw std::runtime_error("serial timeout");
    }
    const auto ms =
        std::chrono::ceil<std::chrono::milliseconds>(remaining).count();
    pollfd descriptor{fd, events, 0};
    const int result = ::poll(
        &descriptor, 1, static_cast<int>(std::min<long long>(ms, INT_MAX)));
    if (result < 0 && errno == EINTR) {
      continue;
    }
    if (result < 0) {
      fail("poll");
    }
    if (result == 0) {
      continue;
    }
    if ((descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0) {
      throw std::runtime_error("serial device disconnected");
    }
    if ((descriptor.revents & events) != 0) {
      return;
    }
  }
}

Clock::time_point deadline_after(std::chrono::milliseconds timeout) {
  if (timeout <= std::chrono::milliseconds::zero() ||
      timeout > std::chrono::hours(24)) {
    throw std::invalid_argument("timeout must be between 0 and 24 hours");
  }
  return Clock::now() + timeout;
}

} // namespace

Grbl::Grbl(const std::string &device) {
  fd_ = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
  if (fd_ < 0) {
    fail("open serial device");
  }
  try {
    termios options{};
    if (::tcgetattr(fd_, &options) < 0) {
      fail("tcgetattr");
    }
    ::cfmakeraw(&options);
    options.c_cflag &= ~(CSIZE | CSTOPB | PARENB | CRTSCTS);
    options.c_cflag |= CS8 | CLOCAL | CREAD;
    if (::cfsetispeed(&options, B115200) < 0 ||
        ::cfsetospeed(&options, B115200) < 0 ||
        ::tcsetattr(fd_, TCSANOW, &options) < 0) {
      fail("configure serial device");
    }
  } catch (...) {
    ::close(fd_);
    fd_ = -1;
    throw;
  }
}

Grbl::~Grbl() {
  if (fd_ >= 0) {
    ::close(fd_);
  }
}

void Grbl::write_all(std::string_view data, Clock::time_point deadline) {
  while (!data.empty()) {
    wait_for(fd_, POLLOUT, deadline);
    const auto count = ::write(fd_, data.data(), data.size());
    if (count < 0 && (errno == EINTR || errno == EAGAIN)) {
      continue;
    }
    if (count < 0) {
      fail("write serial device");
    }
    if (count == 0) {
      throw std::runtime_error("serial write made no progress");
    }
    data.remove_prefix(static_cast<std::size_t>(count));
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
    wait_for(fd_, POLLIN, deadline);
    char buffer[256];
    const auto count = ::read(fd_, buffer, sizeof(buffer));
    if (count < 0 && (errno == EINTR || errno == EAGAIN)) {
      continue;
    }
    if (count < 0) {
      fail("read serial device");
    }
    if (count == 0) {
      throw std::runtime_error("serial device disconnected");
    }
    input_.append(buffer, static_cast<std::size_t>(count));
  }
}

void Grbl::reset(std::chrono::milliseconds timeout) {
  const auto deadline = deadline_after(timeout);
  synchronized_ = false;
  input_.clear();
  if (::tcflush(fd_, TCIFLUSH) < 0) {
    fail("flush serial input");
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
