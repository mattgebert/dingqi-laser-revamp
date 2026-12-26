#pragma once

#include "dingqi/raster.hpp"

#include <QMainWindow>

class QComboBox;
class QDoubleSpinBox;
class QPushButton;
class QGraphicsScene;
class QGraphicsView;
class QLabel;
class QSpinBox;
class QTabWidget;

class MainWindow final : public QMainWindow {
public:
  explicit MainWindow(QWidget *parent = nullptr);

private:
  void open_image();
  void generate();
  void export_gcode();
  void invalidate_job();
  void show_image(const QImage &image, QLabel *target);

  QImage source_;
  dingqi::RasterJob job_;
  QTabWidget *tabs_ = nullptr;
  QLabel *source_preview_ = nullptr;
  QLabel *processed_preview_ = nullptr;
  QLabel *summary_ = nullptr;
  QLabel *preview_info_ = nullptr;
  QGraphicsScene *scene_ = nullptr;
  QGraphicsView *view_ = nullptr;
  QPushButton *export_button_ = nullptr;
  QSpinBox *width_ = nullptr;
  QDoubleSpinBox *pitch_ = nullptr;
  QSpinBox *exposure_ = nullptr;
  QSpinBox *power_ = nullptr;
  QDoubleSpinBox *gamma_ = nullptr;
  QSpinBox *brightness_ = nullptr;
  QSpinBox *contrast_ = nullptr;
  QComboBox *dither_ = nullptr;
};
