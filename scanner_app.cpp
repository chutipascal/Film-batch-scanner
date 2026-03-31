#include "scanner_app.h"
#include "photo_editor.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QVBoxLayout>

ScannerApp::ScannerApp() {
  setWindowTitle("Visor de Negativos - Epson V600 (Ultimate Edition)");
  resize(1200, 950);

  // 1. CARGAR CONFIGURACIÓN AL INICIO
  loadConfig();

  QVBoxLayout *mainLayout = new QVBoxLayout(this);

  QLabel *lblTitle = new QLabel("Escaneo de Tira de Negativos (Producción)");
  lblTitle->setStyleSheet(
      "font-size: 18px; font-weight: bold; margin-bottom: 10px; color: #333;");
  lblTitle->setAlignment(Qt::AlignCenter);
  mainLayout->addWidget(lblTitle);

  // --- CONTROLES DE ESCANEO ---
  QHBoxLayout *scanLayout = new QHBoxLayout();

  QLabel *lblDpi = new QLabel("DPI:");
  lblDpi->setStyleSheet("font-weight: bold;");
  scanLayout->addWidget(lblDpi);

  cmbDpi = new QComboBox();
  cmbDpi->addItems({"600", "1200", "2400", "4800"});
  cmbDpi->setMinimumWidth(80);
  scanLayout->addWidget(cmbDpi);

  scanLayout->addSpacing(15);

  QLabel *lblFilm = new QLabel("Tipo:");
  lblFilm->setStyleSheet("font-weight: bold;");
  scanLayout->addWidget(lblFilm);

  cmbFilmType = new QComboBox();
  cmbFilmType->addItem("Blanco y Negro");
  cmbFilmType->addItem("Color (Negativo)");
  cmbFilmType->setMinimumWidth(140);
  scanLayout->addWidget(cmbFilmType);

  scanLayout->addSpacing(20);

  // Botones Individuales
  btnScanStrip1 = new QPushButton("Tira 1");
  connect(btnScanStrip1, &QPushButton::clicked, [this]() { startScan(1); });
  scanLayout->addWidget(btnScanStrip1);

  btnScanStrip2 = new QPushButton("Tira 2");
  connect(btnScanStrip2, &QPushButton::clicked, [this]() { startScan(2); });
  scanLayout->addWidget(btnScanStrip2);

  // Botón Escanear Todo
  btnScanDual = new QPushButton("🚀 ESCANEAR 12 FOTOS (Todo)");
  btnScanDual->setStyleSheet(
      "background-color: #E91E63; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px; font-size: 14px;");
  btnScanDual->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  connect(btnScanDual, &QPushButton::clicked, this, &ScannerApp::startScanDual);
  scanLayout->addWidget(btnScanDual);

  mainLayout->addLayout(scanLayout);

  // --- BARRA INFERIOR (GUARDADO) ---
  QHBoxLayout *saveLayout = new QHBoxLayout();

  btnSaveAuto = new QPushButton("GUARDAR TODO (Auto)");
  btnSaveAuto->setToolTip("Guarda en: " + m_currentSaveDir);
  btnSaveAuto->setStyleSheet(
      "background-color: #4CAF50; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  connect(btnSaveAuto, &QPushButton::clicked, this, &ScannerApp::saveAllAuto);
  btnSaveAuto->setEnabled(false);
  saveLayout->addWidget(btnSaveAuto);

  btnSaveSelect = new QPushButton("GUARDAR TODO EN...");
  btnSaveSelect->setToolTip("Elige carpeta y la establece como predeterminada");
  btnSaveSelect->setStyleSheet(
      "background-color: #009688; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  connect(btnSaveSelect, &QPushButton::clicked, this,
          &ScannerApp::saveAllSelectDir);
  btnSaveSelect->setEnabled(false);
  saveLayout->addWidget(btnSaveSelect);

  mainLayout->addLayout(saveLayout);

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

// --- GESTIÓN DE CONFIGURACIÓN ---
void ScannerApp::loadConfig() {
  QString configPath = QDir::home().filePath(".bscanner");
  QFile file(configPath);
  if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    QTextStream in(&file);
    QString path = in.readLine().trimmed();
    if (!path.isEmpty() && QDir(path).exists()) {
      m_currentSaveDir = path;
      return;
    }
  }
  m_currentSaveDir =
      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
}

void ScannerApp::saveConfig() {
  QString configPath = QDir::home().filePath(".bscanner");
  QFile file(configPath);
  if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    QTextStream out(&file);
    out << m_currentSaveDir;
  }
}

// --- GESTIÓN DE PESTAÑAS ---
void ScannerApp::closeTab(int index) {
  QWidget *widget = tabWidget->widget(index);
  tabWidget->removeTab(index);
  delete widget;
  if (tabWidget->count() == 0) {
    btnSaveAuto->setEnabled(false);
    btnSaveSelect->setEnabled(false);
  }
}

// --- LÓGICA DE NOMBRES ---
QString ScannerApp::getNextFileName(const QDir &dir, bool &limitReached) {
  limitReached = false;
  QStringList filters;
  filters << "SCN*.jpg";
  dir.refresh();
  QStringList files = dir.entryList(filters, QDir::Files);

  int maxNum = 0;
  QRegularExpression re("SCN(\\d+)\\.jpg");
  for (const QString &file : files) {
    QRegularExpressionMatch match = re.match(file);
    if (match.hasMatch()) {
      int num = match.captured(1).toInt();
      if (num > maxNum)
        maxNum = num;
    }
  }

  if (maxNum >= 999999) {
    limitReached = true;
    return "";
  }
  return QString("SCN%1.jpg").arg(maxNum + 1, 6, 10, QChar('0'));
}

// --- GUARDADO ---
void ScannerApp::saveSinglePhoto() {
  PhotoEditor *senderEditor = qobject_cast<PhotoEditor *>(sender());
  if (!senderEditor)
    return;

  QString suggestedName = senderEditor->getFileName();
  QString filter = "Imágenes JPEG (*.jpg)";
  QString fileName = QFileDialog::getSaveFileName(
      this, "Guardar Foto", QDir(m_currentSaveDir).filePath(suggestedName),
      filter);

  if (fileName.isEmpty())
    return;

  cv::Mat img = senderEditor->getProcessedImage();
  if (!img.empty()) {
    try {
      cv::imwrite(fileName.toStdString(), img);
    } catch (...) {
      QMessageBox::critical(this, "Error", "Error al guardar.");
    }
  }
}

void ScannerApp::saveAllAuto() { performBatchSave(m_currentSaveDir); }

void ScannerApp::saveAllSelectDir() {
  QString dir = QFileDialog::getExistingDirectory(
      this, "Seleccionar Carpeta", m_currentSaveDir,
      QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
  if (!dir.isEmpty()) {
    m_currentSaveDir = dir;
    saveConfig();
    btnSaveAuto->setToolTip("Guarda en: " + m_currentSaveDir);
    performBatchSave(m_currentSaveDir);
  }
}

void ScannerApp::performBatchSave(QString targetDirPath) {
  if (tabWidget->count() == 0)
    return;
  QDir dir(targetDirPath);
  if (!dir.exists())
    return;

  bool limitReached = false;
  getNextFileName(dir, limitReached);
  if (limitReached) {
    if (QMessageBox::question(this, "Límite", "Crear carpeta nueva?",
                              QMessageBox::Yes | QMessageBox::No) ==
        QMessageBox::Yes) {
      QString newFolderName =
          "Archivados_" +
          QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
      if (dir.mkdir(newFolderName))
        dir.cd(newFolderName);
      else
        return;
    } else
      return;
  }

  int count = 0;
  for (int i = 0; i < tabWidget->count(); ++i) {
    PhotoEditor *editor = qobject_cast<PhotoEditor *>(tabWidget->widget(i));
    if (editor) {
      bool dummy;
      QString name = getNextFileName(dir, dummy);
      cv::Mat img = editor->getProcessedImage();
      if (!img.empty()) {
        cv::imwrite(dir.filePath(name).toStdString(), img);
        count++;
      }
    }
  }
  QMessageBox::information(
      this, "Hecho",
      QString("Guardadas %1 fotos en:\n%2").arg(count).arg(dir.absolutePath()));
}

// --- HELPER DE PROCESADO ---
void ScannerApp::processAndAddPhoto(cv::Mat photo, int stripNum, int photoNum,
                                    bool isColorNeg) {
  if (photo.empty() || photo.cols < 50 || photo.rows < 50)
    return;

  // Recorte de Seguridad (Overscan del 4%)
  int marginX = photo.cols * 0.04;
  int marginY = photo.rows * 0.04;
  cv::Rect safeRoi(marginX, marginY, photo.cols - 2 * marginX,
                   photo.rows - 2 * marginY);

  photo = photo(safeRoi).clone();

  // Aseguramos que siempre tenga 3 canales para evitar crashes
  if (photo.channels() == 1) {
    cv::cvtColor(photo, photo, cv::COLOR_GRAY2BGR);
  }

  cv::rotate(photo, photo, cv::ROTATE_90_CLOCKWISE);

  if (isColorNeg) {
    // --- PROCESADO COLOR ---
    std::vector<cv::Mat> channels;
    cv::split(photo, channels);
    if (channels.size() >= 3) {
      for (int c = 0; c < 3; c++) {
        cv::normalize(channels[c], channels[c], 0, 255, cv::NORM_MINMAX);
      }
      cv::merge(channels, photo);
    }
  } else {
    // --- PROCESADO BLANCO Y NEGRO ---
    // 1. Desaturación Total: Convertimos a gris real
    cv::cvtColor(photo, photo, cv::COLOR_BGR2GRAY);
    // 2. Lo devolvemos a BGR (3 canales) para que la UI no se vuelva loca
    cv::cvtColor(photo, photo, cv::COLOR_GRAY2BGR);

    // 3. Normalizamos el contraste (ahora sobre un gris puro)
    cv::normalize(photo, photo, 0, 255, cv::NORM_MINMAX);
  }

  QString fileName = QString("Foto_%1-%2.jpg").arg(stripNum).arg(photoNum);
  QString infoText = QString("TIRA %1 - FOTO %2  |  %3 x %4 px")
                         .arg(stripNum)
                         .arg(photoNum)
                         .arg(photo.cols)
                         .arg(photo.rows);

  PhotoEditor *editor = new PhotoEditor(photo, infoText, fileName);
  connect(editor, &PhotoEditor::saveRequested, this,
          &ScannerApp::saveSinglePhoto);
  tabWidget->addTab(editor, QString("%1-%2").arg(stripNum).arg(photoNum));
}
// --- ESCANEO INDIVIDUAL (LEGACY) ---
void ScannerApp::startScan(int stripNumber) {
  int dpi = cmbDpi->currentText().toInt();
  bool isColorNeg = (cmbFilmType->currentIndex() == 1);

  double x_pos = (stripNumber == 2) ? 39.5 : 2.5;

  btnScanStrip1->setEnabled(false);
  btnScanStrip2->setEnabled(false);
  btnScanDual->setEnabled(false);
  cmbDpi->setEnabled(false);
  cmbFilmType->setEnabled(false);

  lblStatus->setText("Escaneando...");
  QCoreApplication::processEvents();

  QString errorMsg;
  cv::Mat strip;
  try {
    strip = scanner.scan_strip(dpi, x_pos, 0.0, errorMsg);
  } catch (...) {
    errorMsg = "Error escaneo";
  }

  if (strip.empty()) {
    QMessageBox::critical(this, "Error", errorMsg);
    btnScanStrip1->setEnabled(true);
    btnScanStrip2->setEnabled(true);
    btnScanDual->setEnabled(true);
    cmbDpi->setEnabled(true);
    cmbFilmType->setEnabled(true);
    return;
  }

  cv::bitwise_not(strip, strip);

  double offset_Y_mm = 9.0;
  double photo_H_mm = 36.0;
  double gap_mm = 2.0;
  double px_per_mm = (double)strip.cols / 24.0;

  for (int i = 0; i < 6; ++i) {
    double y_mm = offset_Y_mm + (i * (photo_H_mm + gap_mm));
    int y_px = (int)(y_mm * px_per_mm);
    int h_px = (int)(photo_H_mm * px_per_mm);

    if (y_px + h_px <= strip.rows) {
      cv::Rect roi(0, y_px, strip.cols, h_px);
      processAndAddPhoto(strip(roi).clone(), stripNumber, i + 1, isColorNeg);
    }
  }

  lblStatus->setText("Listo.");
  btnScanStrip1->setEnabled(true);
  btnScanStrip2->setEnabled(true);
  btnScanDual->setEnabled(true);
  btnSaveAuto->setEnabled(true);
  btnSaveSelect->setEnabled(true);
  cmbDpi->setEnabled(true);
  cmbFilmType->setEnabled(true);
}

// --- ESCANEO DUAL (NUEVO) ---
void ScannerApp::startScanDual() {
  int dpi = cmbDpi->currentText().toInt();
  bool isColorNeg = (cmbFilmType->currentIndex() == 1);

  btnScanStrip1->setEnabled(false);
  btnScanStrip2->setEnabled(false);
  btnScanDual->setEnabled(false);
  btnSaveAuto->setEnabled(false);
  btnSaveSelect->setEnabled(false);
  cmbDpi->setEnabled(false);
  cmbFilmType->setEnabled(false);

  lblStatus->setText("Escaneando SUPERFICIE COMPLETA (Tardará un poco)...");
  lblStatus->setStyleSheet("color: magenta; font-weight: bold;");
  QCoreApplication::processEvents();

  QString errorMsg;
  cv::Mat bigImage;

  try {
    // Escanea 62mm de ancho desde la posición 2.5
    bigImage = scanner.scan_strip(dpi, 2.5, 62.0, errorMsg);
  } catch (const std::exception &e) {
    errorMsg = e.what();
  }

  if (bigImage.empty()) {
    QMessageBox::critical(this, "Error", errorMsg);
    btnScanStrip1->setEnabled(true);
    btnScanStrip2->setEnabled(true);
    btnScanDual->setEnabled(true);
    cmbDpi->setEnabled(true);
    cmbFilmType->setEnabled(true);
    return;
  }

  lblStatus->setText("Procesando...");
  QCoreApplication::processEvents();

  cv::bitwise_not(bigImage, bigImage);
  tabWidget->clear();

  double scan_W_total_mm = 62.0;
  double px_per_mm = (double)bigImage.cols / scan_W_total_mm;

  int x1_px = 0;                            // Tira 1 en 0mm
  int x2_px = (int)(37.0 * px_per_mm);      // Tira 2 empieza a +37mm
  int w_strip_px = (int)(24.0 * px_per_mm); // Ancho de tira 24mm

  double offset_Y_mm = 9.0;
  double photo_H_mm = 36.0;
  double gap_mm = 2.0;

  // Tira 1
  if (x1_px + w_strip_px <= bigImage.cols) {
    cv::Rect roi1(x1_px, 0, w_strip_px, bigImage.rows);
    cv::Mat strip1 = bigImage(roi1);
    for (int i = 0; i < 6; ++i) {
      double y_mm = offset_Y_mm + (i * (photo_H_mm + gap_mm));
      int y_px = (int)(y_mm * px_per_mm);
      int h_px = (int)(photo_H_mm * px_per_mm);
      if (y_px + h_px <= strip1.rows) {
        cv::Rect r(0, y_px, strip1.cols, h_px);
        processAndAddPhoto(strip1(r).clone(), 1, i + 1, isColorNeg);
      }
    }
  }

  // Tira 2
  if (x2_px + w_strip_px <= bigImage.cols) {
    cv::Rect roi2(x2_px, 0, w_strip_px, bigImage.rows);
    cv::Mat strip2 = bigImage(roi2);
    for (int i = 0; i < 6; ++i) {
      double y_mm = offset_Y_mm + (i * (photo_H_mm + gap_mm));
      int y_px = (int)(y_mm * px_per_mm);
      int h_px = (int)(photo_H_mm * px_per_mm);
      if (y_px + h_px <= strip2.rows) {
        cv::Rect r(0, y_px, strip2.cols, h_px);
        processAndAddPhoto(strip2(r).clone(), 2, i + 1, isColorNeg);
      }
    }
  }

  lblStatus->setText("12 Fotos listas.");
  lblStatus->setStyleSheet("color: green; font-weight: bold;");

  btnScanStrip1->setEnabled(true);
  btnScanStrip2->setEnabled(true);
  btnScanDual->setEnabled(true);
  btnSaveAuto->setEnabled(true);
  btnSaveSelect->setEnabled(true);
  cmbDpi->setEnabled(true);
  cmbFilmType->setEnabled(true);
}
