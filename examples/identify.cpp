#include "dingqi/grbl.hpp"

#include <QCoreApplication>

#include <chrono>
#include <exception>
#include <iostream>

int main(int argc, char **argv) {
  QCoreApplication application(argc, argv);
  if (argc != 2) {
    std::cerr << "Usage: dingqi-identify /dev/ttyUSB0 (or COM3 on Windows)\n";
    return 2;
  }
  try {
    dingqi::Grbl controller(argv[1]);
    std::cout << "Wait for the controller to finish booting, then press Enter "
                 "to reset it and read its GRBL build information.\n";
    if (std::cin.get() == std::char_traits<char>::eof()) {
      std::cerr << "No confirmation received; not resetting the controller.\n";
      return 1;
    }
    using namespace std::chrono_literals;
    controller.reset(5s);
    const auto response = controller.command("$I", 5s);
    for (const auto &message : response.messages) {
      std::cout << message << '\n';
    }
    return response.status == dingqi::Response::Status::ok ? 0 : 1;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
