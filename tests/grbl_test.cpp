#include "dingqi/grbl.hpp"

#include <QCoreApplication>

#include <chrono>
#include <cstdlib>
#include <exception>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <stdexcept>
#include <string>
#include <termios.h>
#include <thread>
#include <unistd.h>

using namespace std::chrono_literals;

namespace {
void check(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

template <typename Exception, typename Function>
void expect_throw(Function function) {
  try {
    function();
  } catch (const Exception &) {
    return;
  }
  throw std::runtime_error("expected exception");
}

void expect_bytes(int fd, const std::string &expected) {
  std::string actual;
  while (actual.size() < expected.size()) {
    pollfd descriptor{fd, POLLIN, 0};
    check(::poll(&descriptor, 1, 3000) > 0, "controller timed out");
    char ch = 0;
    check(::read(fd, &ch, 1) == 1, "controller read failed");
    actual += ch;
  }
  check(actual == expected, "unexpected serial output");
}

void reply(int fd, const std::string &data) {
  std::size_t written = 0;
  while (written < data.size()) {
    const auto count =
        ::write(fd, data.data() + written, data.size() - written);
    check(count > 0, "controller write failed");
    written += static_cast<std::size_t>(count);
  }
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication application(argc, argv);
  try {
    const int master = ::posix_openpt(O_RDWR | O_NOCTTY);
    check(master >= 0, "posix_openpt failed");
    check(::grantpt(master) == 0 && ::unlockpt(master) == 0,
          "pty setup failed");
    const char *path = ::ptsname(master);
    check(path != nullptr, "ptsname failed");
    dingqi::Grbl grbl(path);
    termios settings{};
    const int termios_result = ::tcgetattr(master, &settings);
    check(
        termios_result == 0 && ::cfgetispeed(&settings) == B115200 &&
            ::cfgetospeed(&settings) == B115200 &&
            (settings.c_cflag & CSIZE) == CS8 &&
            (settings.c_cflag & (PARENB | CSTOPB | CRTSCTS)) == 0,
        "serial device is not configured for 115200 8N1 without flow control");
    std::exception_ptr controller_error;
    std::thread controller([&] {
      try {
        expect_bytes(master, "\x18");
        reply(master, "Grbl 1.");
        reply(master, "1h ['$' for help]\r\n");
        expect_bytes(master, "G0 X1\n");
        reply(master, "<Idle|MPos:0,0,0>\r\nok\r\n");
        expect_bytes(master, "G1 X2\n");
        reply(master, "error:2\r\n");
        expect_bytes(master, "?");
        reply(master, "<Idle>\r\n");
        expect_bytes(master, "M5\n");
        reply(master, "ok\r\n");
        expect_bytes(master, "G4 P1\n");
        expect_bytes(master, "!");
        expect_bytes(master, "\x18");
        reply(master, "ok\r\nGrbl 1.1h ['$' for help]\r\n");
        expect_bytes(master, "$X\n");
        reply(master, "ALARM:1\r\n");
        expect_bytes(master, "\x18");
        reply(master, "Grbl 1.1h ['$' for help]\r\n");
        expect_bytes(master, "M5\n");
        reply(master, "Grbl 1.1h ['$' for help]\r\n");
      } catch (...) {
        controller_error = std::current_exception();
      }
    });

    try {
      expect_throw<std::logic_error>([&] { grbl.command("M5", 1s); });
      grbl.reset(2s);
      expect_throw<std::invalid_argument>([&] { grbl.command("M5\nG0", 1s); });
      expect_throw<std::invalid_argument>([&] { grbl.command("G0!X1", 1s); });
      expect_throw<std::invalid_argument>(
          [&] { grbl.command(std::string(80, 'X'), 1s); });
      auto result = grbl.command("G0 X1", 2s);
      check(result.status == dingqi::Response::Status::ok &&
                result.messages.size() == 2 &&
                result.messages[0] == "<Idle|MPos:0,0,0>",
            "status or acknowledgement lost");
      result = grbl.command("G1 X2", 2s);
      check(result.status == dingqi::Response::Status::error, "error lost");
      grbl.realtime('?', 1s);
      result = grbl.command("M5", 2s);
      check(result.messages.size() == 2 && result.messages[0] == "<Idle>",
            "real-time status lost");
      expect_throw<std::runtime_error>([&] { grbl.command("G4 P1", 50ms); });
      expect_throw<std::logic_error>([&] { grbl.command("M5", 1s); });
      grbl.realtime('!', 1s);
      grbl.reset(2s);
      result = grbl.command("$X", 2s);
      check(result.status == dingqi::Response::Status::alarm, "alarm lost");
      expect_throw<std::logic_error>([&] { grbl.command("M5", 1s); });
      grbl.reset(2s);
      result = grbl.command("M5", 2s);
      check(result.status == dingqi::Response::Status::reset, "reset lost");
      expect_throw<std::logic_error>([&] { grbl.command("M5", 1s); });
    } catch (...) {
      controller.join();
      ::close(master);
      throw;
    }
    controller.join();
    ::close(master);
    if (controller_error) {
      std::rethrow_exception(controller_error);
    }
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
