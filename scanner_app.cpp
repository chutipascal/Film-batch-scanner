#include "scanner_app.h"
#include "photo_editor.h"
#include <QCoreApplication>
#include <QDebug>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QStandardPaths>
#include <QVBoxLayout>

ScannerApp::ScannerApp() {
  setWindowTitle("Visor de Negativos - Epson V600 (Producción)");
  resize(1150, 900); // Un poco más ancho para el nuevo selector

  QVBoxLayout *mainLayout = new QVBoxLayout(this);

  QLabel *lblTitle = new QLabel("Escaneo de Tira de Negativos (Doble Tira)");
  lblTitle->setStyleSheet(
      "font-size: 18px; font-weight: bold; margin-bottom: 10px; color: #333;");
  lblTitle->setAlignment(Qt::AlignCenter);
  mainLayout->addWidget(lblTitle);

  // --- BARRA DE CONTROLES ---
  QHBoxLayout *controlsLayout = new QHBoxLayout();

  // 1. Selector DPI
  QLabel *lblDpi = new QLabel("DPI:");
  lblDpi->setStyleSheet("font-weight: bold;");
  controlsLayout->addWidget(lblDpi);

  cmbDpi = new QComboBox();
  cmbDpi->addItems({"600", "1200", "2400", "4800"});
  cmbDpi->setMinimumWidth(80);
  controlsLayout->addWidget(cmbDpi);

  controlsLayout->addSpacing(15);

  // 2. Selector TIPO DE FILM (NUEVO)
  QLabel *lblFilm = new QLabel("Tipo:");
  lblFilm->setStyleSheet("font-weight: bold;");
  controlsLayout->addWidget(lblFilm);

  cmbFilmType = new QComboBox();
  cmbFilmType->addItem("Blanco y Negro");   // Índice 0
  cmbFilmType->addItem("Color (Negativo)"); // Índice 1
  cmbFilmType->setMinimumWidth(140);
  controlsLayout->addWidget(cmbFilmType);

  controlsLayout->addSpacing(20);

  // 3. Botones de Escaneo
  btnScanStrip1 = new QPushButton("TIRA 1 (Izq)");
  btnScanStrip1->setStyleSheet(
      "background-color: #2196F3; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  btnScanStrip1->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  connect(btnScanStrip1, &QPushButton::clicked, [this]() { startScan(1); });
  controlsLayout->addWidget(btnScanStrip1);

  btnScanStrip2 = new QPushButton("TIRA 2 (Der)");
  btnScanStrip2->setStyleSheet(
      "background-color: #9C27B0; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  btnScanStrip2->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  connect(btnScanStrip2, &QPushButton::clicked, [this]() { startScan(2); });
  controlsLayout->addWidget(btnScanStrip2);

  // 4. Guardar
  btnSaveAll = new QPushButton("GUARDAR TODO");
  btnSaveAll->setStyleSheet(
      "background-color: #4CAF50; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  connect(btnSaveAll, &QPushButton::clicked, this, &ScannerApp::saveAllPhotos);
  btnSaveAll->setEnabled(false);
  controlsLayout->addWidget(btnSaveAll);

  mainLayout->addLayout(controlsLayout);

  lblStatus = new QLabel("Estado: Listo");
  lblStatus->setAlignment(Qt::AlignCenter);
  lblStatus->setStyleSheet("font-size: 12px; margin-top: 5px;");
  mainLayout->addWidget(lblStatus);

  tabWidget = new QTabWidget();
  tabWidget->setStyleSheet(
      "QTabBar::tab { height: 30px; width: 100px; font-weight: bold; }");
  tabWidget->setTabsClosable(true);
  connect(tabWidget, &QTabWidget::tabCloseRequested, this,
          &ScannerApp::closeTab);
  mainLayout->addWidget(tabWidget);
}

void ScannerApp::closeTab(int index) {
  QWidget *widget = tabWidget->widget(index);
  tabWidget->removeTab(index);
  delete widget;
  if (tabWidget->count() == 0)
    btnSaveAll->setEnabled(false);
}

void ScannerApp::saveSinglePhoto() {
  PhotoEditor *senderEditor = qobject_cast<PhotoEditor *>(sender());
  if (!senderEditor)
    return;

  QString path =
      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
  QDir dir(path);
  QString fullPath = dir.filePath(senderEditor->getFileName());

  cv::Mat img = senderEditor->getProcessedImage();
  if (!img.empty()) {
    try {
      cv::imwrite(fullPath.toStdString(), img);
      QMessageBox::information(this, "Guardado",
                               "Guardado en Imágenes:\n" +
                                   senderEditor->getFileName());
    } catch (...) {
      QMessageBox::critical(this, "Error", "Error al guardar.");
    }
  }
}

void ScannerApp::saveAllPhotos() {
  if (tabWidget->count() == 0)
    return;
  QString path =
      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
  QDir dir(path);
  int count = 0;

  for (int i = 0; i < tabWidget->count(); ++i) {
    PhotoEditor *editor = qobject_cast<PhotoEditor *>(tabWidget->widget(i));
    if (editor) {
      cv::Mat img = editor->getProcessedImage();
      if (!img.empty()) {
        QString fullPath = dir.filePath(editor->getFileName());
        cv::imwrite(fullPath.toStdString(), img);
        count++;
      }
    }
  }
  QMessageBox::information(
      this, "Completado",
      QString("Se guardaron %1 fotos en Imágenes.").arg(count));
}

void ScannerApp::startScan(int stripNumber) {
  int dpi = cmbDpi->currentText().toInt();
  bool isColorNeg = (cmbFilmType->currentIndex() == 1); // Indice 1 es Color

  // Bloquear UI
  btnScanStrip1->setEnabled(false);
  btnScanStrip2->setEnabled(false);
  btnSaveAll->setEnabled(false);
  cmbDpi->setEnabled(false);
  cmbFilmType->setEnabled(false); // Bloquear selector tipo

  double x_pos = (stripNumber == 2) ? (2.5 + 37.0) : 2.5;

  lblStatus->setText(QString("Escaneando TIRA %1 a %2 DPI (%3)...")
                         .arg(stripNumber)
                         .arg(dpi)
                         .arg(isColorNeg ? "Color" : "B/N"));
  lblStatus->setStyleSheet("color: blue; font-weight: bold;");
  QCoreApplication::processEvents();

  QString errorMsg;
  cv::Mat strip;

  try {
    strip = scanner.scan_strip(dpi, x_pos, errorMsg);
  } catch (const std::exception &e) {
    errorMsg = QString("Excepción SANE: %1").arg(e.what());
  } catch (...) {
    errorMsg = "Error desconocido.";
  }

  if (strip.empty()) {
    QMessageBox::critical(this, "Error", errorMsg);
    lblStatus->setText("Error: " + errorMsg);
    lblStatus->setStyleSheet("color: red;");
    btnScanStrip1->setEnabled(true);
    btnScanStrip2->setEnabled(true);
    cmbDpi->setEnabled(true);
    cmbFilmType->setEnabled(true);
    return;
  }

  lblStatus->setText("Procesando: Inversión y corrección de color...");
  QCoreApplication::processEvents();

  try {
    // 1. Inversión inicial (Negativo -> Positivo "con máscara azulada")
    cv::bitwise_not(strip, strip);

    // Si no queremos mezclar tiras, limpiamos.
    tabWidget->clear();

    double offset_Y_mm = 7.6;
    double photo_H_mm = 36.0;
    double gap_mm = 2.0;
    double scan_W_mm = 24.0;
    double px_per_mm = (double)strip.cols / scan_W_mm;

    for (int i = 0; i < 6; ++i) {
      double y_mm = offset_Y_mm + (i * (photo_H_mm + gap_mm));
      int y_px = (int)(y_mm * px_per_mm);
      int h_px = (int)(photo_H_mm * px_per_mm);

      if (y_px < 0)
        y_px = 0;
      if (y_px >= strip.rows)
        continue;
      if (y_px + h_px > strip.rows)
        h_px = strip.rows - y_px;

      if (h_px > 10 && strip.cols > 10) {
        cv::Rect roi(0, y_px, strip.cols, h_px);
        cv::Mat photo = strip(roi).clone();
        cv::rotate(photo, photo, cv::ROTATE_90_CLOCKWISE);

        // Evitar procesar imagen vacía
        if (cv::countNonZero(cv::mean(photo)) > 0) {

          if (isColorNeg) {
            // ---> PROCESADO COLOR (Remover Máscara Naranja) <---
            // Estrategia: "Auto-niveles por Canal".
            // Separamos R, G, B y normalizamos cada uno de 0 a 255
            // independientemente. Esto elimina la dominante de color de la
            // máscara.
            std::vector<cv::Mat> channels;
            cv::split(photo, channels);

            for (int c = 0; c < 3; c++) {
              // NORM_MINMAX estira el histograma de cada canal
              cv::normalize(channels[c], channels[c], 0, 255, cv::NORM_MINMAX);
            }
            cv::merge(channels, photo);
          } else {
            // ---> PROCESADO B/N <---
            // Normalización global (conserva tintes sepia si los hubiera, pero
            // maximiza contraste)
            cv::normalize(photo, photo, 0, 255, cv::NORM_MINMAX);
          }
        }

        QString fileName =
            QString("Foto_%1-%2.jpg").arg(stripNumber).arg(i + 1);
        QString infoText = QString("TIRA %1 - FOTO %2  |  %3 x %4 px")
                               .arg(stripNumber)
                               .arg(i + 1)
                               .arg(photo.cols)
                               .arg(photo.rows);

        PhotoEditor *editor = new PhotoEditor(photo, infoText, fileName);
        connect(editor, &PhotoEditor::saveRequested, this,
                &ScannerApp::saveSinglePhoto);

        tabWidget->addTab(editor, QString("%1-%2").arg(stripNumber).arg(i + 1));
      }
    }

    lblStatus->setText("Estado: Proceso finalizado.");
    lblStatus->setStyleSheet("color: green; font-weight: bold;");

  } catch (const std::exception &e) {
    QMessageBox::critical(this, "Error",
                          QString("Fallo al procesar: %1").arg(e.what()));
  }

  // Restaurar UI
  btnScanStrip1->setEnabled(true);
  btnScanStrip2->setEnabled(true);
  btnSaveAll->setEnabled(true);
  cmbDpi->setEnabled(true);
  cmbFilmType->setEnabled(true);
}
