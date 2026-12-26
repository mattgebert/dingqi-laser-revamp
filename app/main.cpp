#include "mainwindow.hpp"

#include <QApplication>

int main(int argc, char **argv) {
  QApplication application(argc, argv);
  QCoreApplication::setApplicationName("Dingqi Laser");
  QCoreApplication::setOrganizationName("Dingqi");
  MainWindow window;
  window.show();
  return application.exec();
}
