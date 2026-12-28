#include "mainwindow.hpp"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStatusBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include <exception>
#include <utility>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
  setWindowTitle("Dingqi Laser — Image to G-code");
  resize(1050, 700);
  tabs_ = new QTabWidget(this);
  setCentralWidget(tabs_);

  auto *image_tab = new QWidget(tabs_);
  auto *image_layout = new QHBoxLayout(image_tab);
  auto *controls = new QWidget(image_tab);
  auto *form = new QFormLayout(controls);

  auto *open = new QPushButton("Open image…", controls);
  connect(open, &QPushButton::clicked, this, [this] { open_image(); });
  form->addRow(open);
  width_ = new QSpinBox(controls);
  width_->setRange(1, 10000);
  width_->setValue(128);
  form->addRow("Maximum raster width (px)", width_);
  pitch_ = new QDoubleSpinBox(controls);
  pitch_->setRange(0.01, 20.0);
  pitch_->setDecimals(2);
  pitch_->setSingleStep(0.05);
  pitch_->setValue(0.20);
  pitch_->setSuffix(" mm/pixel");
  form->addRow("Pixel pitch", pitch_);
  exposure_ = new QSpinBox(controls);
  exposure_->setRange(1, 10000);
  exposure_->setValue(10);
  exposure_->setSuffix(" ms");
  form->addRow("Exposure per pixel", exposure_);
  power_ = new QSpinBox(controls);
  power_->setRange(0, 1000);
  power_->setValue(0);
  form->addRow("Maximum laser power (S)", power_);
  gamma_ = new QDoubleSpinBox(controls);
  gamma_->setRange(0.1, 4.0);
  gamma_->setSingleStep(0.1);
  gamma_->setDecimals(1);
  gamma_->setValue(1.0);
  form->addRow("Gamma", gamma_);
  brightness_ = new QSpinBox(controls);
  brightness_->setRange(-100, 100);
  form->addRow("Brightness", brightness_);
  contrast_ = new QSpinBox(controls);
  contrast_->setRange(-100, 100);
  form->addRow("Contrast", contrast_);
  dither_ = new QComboBox(controls);
  dither_->addItem("None");
  dither_->addItem("Ordered 8×8");
  dither_->addItem("Floyd–Steinberg");
  form->addRow("Dithering", dither_);
  const auto invalidate = [this] { invalidate_job(); };
  connect(width_, &QSpinBox::valueChanged, this, invalidate);
  connect(pitch_, &QDoubleSpinBox::valueChanged, this, invalidate);
  connect(exposure_, &QSpinBox::valueChanged, this, invalidate);
  connect(power_, &QSpinBox::valueChanged, this, invalidate);
  connect(gamma_, &QDoubleSpinBox::valueChanged, this, invalidate);
  connect(brightness_, &QSpinBox::valueChanged, this, invalidate);
  connect(contrast_, &QSpinBox::valueChanged, this, invalidate);
  connect(dither_, &QComboBox::currentIndexChanged, this, invalidate);
  auto *generate_button = new QPushButton("Generate preview", controls);
  connect(generate_button, &QPushButton::clicked, this, [this] { generate(); });
  form->addRow(generate_button);
  export_button_ = new QPushButton("Export G-code…", controls);
  export_button_->setEnabled(false);
  connect(export_button_, &QPushButton::clicked, this,
          [this] { export_gcode(); });
  form->addRow(export_button_);
  form->addRow(new QLabel(
      "Safety: output is a file only; it is never sent to the laser here. "
      "Maximum power defaults to zero. Confirm machine bounds, $30, laser "
      "wiring and interlocks before export/use. Software is not an interlock.",
      controls));
  auto *scroll = new QScrollArea(image_tab);
  scroll->setWidgetResizable(true);
  scroll->setWidget(controls);
  scroll->setMinimumWidth(330);
  image_layout->addWidget(scroll);
  auto *previews = new QWidget(image_tab);
  auto *images_layout = new QVBoxLayout(previews);
  auto *images = new QHBoxLayout();
  auto *source_column = new QVBoxLayout();
  source_column->addWidget(new QLabel("Source image", previews));
  source_preview_ = new QLabel("Open an image to begin.", previews);
  source_preview_->setAlignment(Qt::AlignCenter);
  source_preview_->setMinimumSize(220, 300);
  source_preview_->setStyleSheet(
      "QLabel { background: #202020; color: white; }");
  source_column->addWidget(source_preview_, 1);
  images->addLayout(source_column, 1);
  auto *processed_column = new QVBoxLayout();
  processed_column->addWidget(new QLabel("Processed grayscale", previews));
  processed_preview_ =
      new QLabel("Generate a preview to see grayscale.", previews);
  processed_preview_->setAlignment(Qt::AlignCenter);
  processed_preview_->setMinimumSize(220, 300);
  processed_preview_->setStyleSheet(
      "QLabel { background: #202020; color: white; }");
  processed_column->addWidget(processed_preview_, 1);
  images->addLayout(processed_column, 1);
  images_layout->addLayout(images, 1);
  summary_ = new QLabel("No image loaded.", previews);
  images_layout->addWidget(summary_);
  image_layout->addWidget(previews, 1);
  tabs_->addTab(image_tab, "Image conversion");

  auto *preview_tab = new QWidget(tabs_);
  auto *preview_layout = new QVBoxLayout(preview_tab);
  preview_info_ = new QLabel(
      "Preview shows the raster cells receiving nonzero power. It is not a "
      "machine simulation; check the exported G-code and coordinate bounds.",
      preview_tab);
  preview_layout->addWidget(preview_info_);
  scene_ = new QGraphicsScene(this);
  view_ = new QGraphicsView(scene_, preview_tab);
  view_->setRenderHint(QPainter::SmoothPixmapTransform, false);
  view_->setMinimumSize(400, 400);
  preview_layout->addWidget(view_);
  tabs_->addTab(preview_tab, "G-code preview");
  statusBar()->showMessage(
      "No image loaded — export is disabled until generation.");
}

void MainWindow::open_image() {
  const QString path = QFileDialog::getOpenFileName(
      this, "Open source image", {},
      "Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp);;All files (*)");
  if (path.isEmpty()) {
    return;
  }
  invalidate_job();
  QImageReader reader(path);
  reader.setAutoTransform(true);
  const QSize size = reader.size();
  if (!size.isValid() ||
      static_cast<qint64>(size.width()) * size.height() > 20000000) {
    QMessageBox::warning(this, "Image too large",
                         "Image dimensions are unknown or exceed 20 million "
                         "pixels. Choose a smaller source image.");
    return;
  }
  QImage loaded = reader.read();
  if (loaded.isNull()) {
    QMessageBox::warning(this, "Could not open image", reader.errorString());
    return;
  }
  source_ = std::move(loaded);
  show_image(source_, source_preview_);
  summary_->setText(QString("%1 × %2 px · %3")
                        .arg(source_.width())
                        .arg(source_.height())
                        .arg(QFileInfo(path).fileName()));
  generate();
}

void MainWindow::show_image(const QImage &image, QLabel *target) {
  target->setPixmap(QPixmap::fromImage(image).scaled(
      target->size(), Qt::KeepAspectRatio, Qt::FastTransformation));
}

void MainWindow::generate() {
  if (source_.isNull()) {
    QMessageBox::information(this, "No image", "Open an image first.");
    return;
  }
  dingqi::RasterOptions options;
  options.max_width = width_->value();
  options.pixel_pitch_mm = pitch_->value();
  options.exposure_ms = exposure_->value();
  options.max_power = power_->value();
  options.gamma = gamma_->value();
  options.brightness = brightness_->value();
  options.contrast = contrast_->value();
  options.dither = static_cast<dingqi::DitherMode>(dither_->currentIndex());
  try {
    job_ = dingqi::make_raster_job(source_, options);
    export_button_->setEnabled(!job_.gcode.isEmpty());
    show_image(job_.grayscale, processed_preview_);
    scene_->clear();
    scene_->addPixmap(QPixmap::fromImage(job_.power_preview));
    scene_->setSceneRect(QRectF(job_.power_preview.rect()));
    view_->fitInView(scene_->sceneRect(), Qt::KeepAspectRatio);
    preview_info_->setText(
        QString("Generated G-code power preview · %1 × %2 pixels · %3 × %4 mm")
            .arg(job_.grayscale.width())
            .arg(job_.grayscale.height())
            .arg(job_.width_mm, 0, 'f', 2)
            .arg(job_.height_mm, 0, 'f', 2));
    summary_->setText(QString("%1 × %2 px · %3 × %4 mm · %5 G-code bytes")
                          .arg(job_.grayscale.width())
                          .arg(job_.grayscale.height())
                          .arg(job_.width_mm, 0, 'f', 2)
                          .arg(job_.height_mm, 0, 'f', 2)
                          .arg(job_.gcode.size()));
    statusBar()->showMessage(
        "Preview generated. Laser power is S-based; verify firmware $30 and "
        "machine limits. Nothing has been sent.");
  } catch (const std::exception &error) {
    invalidate_job();
    QMessageBox::warning(this, "Could not generate G-code",
                         QString::fromUtf8(error.what()));
  }
}

void MainWindow::invalidate_job() {
  job_ = {};
  if (export_button_ != nullptr) {
    export_button_->setEnabled(false);
  }
  if (summary_ != nullptr && !source_.isNull()) {
    summary_->setText(
        "Settings changed — regenerate the preview before export.");
  }
  if (scene_ != nullptr) {
    scene_->clear();
  }
  if (preview_info_ != nullptr) {
    preview_info_->setText(
        "Preview is stale. Regenerate to see the current G-code.");
  }
  if (statusBar() != nullptr) {
    statusBar()->showMessage("Preview is stale; regenerate before export.");
  }
}

void MainWindow::export_gcode() {
  if (job_.gcode.isEmpty()) {
    QMessageBox::information(this, "No generated job",
                             "Load an image and generate a preview first.");
    return;
  }
  const QString path = QFileDialog::getSaveFileName(
      this, "Export G-code", "engraving.gcode",
      "G-code (*.gcode *.nc *.tap);;All files (*)");
  if (path.isEmpty()) {
    return;
  }
  QFile output(path);
  if (!output.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
      output.write(job_.gcode.toUtf8()) != job_.gcode.toUtf8().size()) {
    QMessageBox::warning(this, "Export failed",
                         "The G-code file could not be written.");
    return;
  }
  statusBar()->showMessage(
      "G-code exported; review it before loading into a sender.");
}
