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
  setWindowTitle("Visor de Negativos - Epson V600 (Pro)");
  resize(1200, 900);

  // 1. CARGAR CONFIGURACIÓN AL INICIO
  loadConfig();

  QVBoxLayout *mainLayout = new QVBoxLayout(this);

  QLabel *lblTitle = new QLabel("Escaneo de Tira de Negativos (Doble Tira)");
  lblTitle->setStyleSheet(
      "font-size: 18px; font-weight: bold; margin-bottom: 10px; color: #333;");
  lblTitle->setAlignment(Qt::AlignCenter);
  mainLayout->addWidget(lblTitle);

  // --- BARRA SUPERIOR (CONFIGURACIÓN ESCANEO) ---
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

  btnScanStrip1 = new QPushButton("TIRA 1 (Izq)");
  btnScanStrip1->setStyleSheet(
      "background-color: #2196F3; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  btnScanStrip1->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  connect(btnScanStrip1, &QPushButton::clicked, [this]() { startScan(1); });
  scanLayout->addWidget(btnScanStrip1);

  btnScanStrip2 = new QPushButton("TIRA 2 (Der)");
  btnScanStrip2->setStyleSheet(
      "background-color: #9C27B0; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  btnScanStrip2->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  connect(btnScanStrip2, &QPushButton::clicked, [this]() { startScan(2); });
  scanLayout->addWidget(btnScanStrip2);

  mainLayout->addLayout(scanLayout);

  // --- BARRA INFERIOR (BOTONES DE GUARDADO) ---
  QHBoxLayout *saveLayout = new QHBoxLayout();

  // Botón 1: Guardar Auto (Ruta .bscanner)
  btnSaveAuto = new QPushButton("GUARDAR TODO (Auto)");
  btnSaveAuto->setToolTip("Guarda en: " + m_currentSaveDir);
  btnSaveAuto->setStyleSheet(
      "background-color: #4CAF50; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  connect(btnSaveAuto, &QPushButton::clicked, this, &ScannerApp::saveAllAuto);
  btnSaveAuto->setEnabled(false);
  saveLayout->addWidget(btnSaveAuto);

  // Botón 2: Guardar En... (Cambia ruta por defecto)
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

// --- GESTIÓN DE CONFIGURACIÓN ($HOME/.bscanner) ---
void ScannerApp::loadConfig() {
  QString configPath = QDir::home().filePath(".bscanner");
  QFile file(configPath);

  if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    QTextStream in(&file);
    QString path = in.readLine().trimmed();
    if (!path.isEmpty() && QDir(path).exists()) {
      m_currentSaveDir = path;
      qDebug() << "Configuración cargada:" << m_currentSaveDir;
      return;
    }
  }
  // Si falla o no existe, usar Pictures por defecto
  m_currentSaveDir =
      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
}

void ScannerApp::saveConfig() {
  QString configPath = QDir::home().filePath(".bscanner");
  QFile file(configPath);
  if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    QTextStream out(&file);
    out << m_currentSaveDir;
    qDebug() << "Configuración guardada:" << m_currentSaveDir;
  }
}

// --- LÓGICA DE NOMBRES SCNxxxxxx ---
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

// Botón individual (Desde el editor)
void ScannerApp::saveSinglePhoto() {
  PhotoEditor *senderEditor = qobject_cast<PhotoEditor *>(sender());
  if (!senderEditor)
    return;

  // Abrir diálogo de selección de archivo
  QString suggestedName = senderEditor->getFileName(); // Ej: Foto_1-1.jpg
  QString filter = "Imágenes JPEG (*.jpg)";

  QString fileName = QFileDialog::getSaveFileName(
      this, "Guardar Foto Individual",
      QDir(m_currentSaveDir).filePath(suggestedName), filter);

  if (fileName.isEmpty())
    return;

  cv::Mat img = senderEditor->getProcessedImage();
  if (!img.empty()) {
    try {
      cv::imwrite(fileName.toStdString(), img);
    } catch (...) {
      QMessageBox::critical(this, "Error", "No se pudo escribir el archivo.");
    }
  }
}

// Botón "Guardar Todo (Auto)"
void ScannerApp::saveAllAuto() { performBatchSave(m_currentSaveDir); }

// Botón "Guardar Todo En..."
void ScannerApp::saveAllSelectDir() {
  QString dir = QFileDialog::getExistingDirectory(
      this, "Seleccionar Carpeta de Destino", m_currentSaveDir,
      QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
  if (!dir.isEmpty()) {
    m_currentSaveDir = dir;
    saveConfig(); // Actualizar el archivo .bscanner

    // Actualizar tooltip
    btnSaveAuto->setToolTip("Guarda en: " + m_currentSaveDir);

    performBatchSave(m_currentSaveDir);
  }
}

// Lógica común de guardado masivo
void ScannerApp::performBatchSave(QString targetDirPath) {
  if (tabWidget->count() == 0)
    return;

  QDir dir(targetDirPath);
  if (!dir.exists()) {
    QMessageBox::critical(this, "Error", "La carpeta de destino no existe.");
    return;
  }

  // Verificar límite antes de empezar
  bool limitReached = false;
  getNextFileName(dir, limitReached);

  if (limitReached) {
    QMessageBox::StandardButton reply;
    reply =
        QMessageBox::question(this, "Límite Alcanzado",
                              "La carpeta contiene SCN999999.jpg.\n¿Quieres "
                              "crear una subcarpeta nueva y guardar allí?",
                              QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes) {
      QString newFolderName =
          "Archivados_" +
          QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
      if (dir.mkdir(newFolderName)) {
        dir.cd(newFolderName);
        // Opcional: ¿Quieres que esta nueva carpeta sea el defecto a futuro?
        // m_currentSaveDir = dir.absolutePath(); saveConfig();
      } else {
        QMessageBox::critical(this, "Error", "No se pudo crear la carpeta.");
        return;
      }
    } else {
      return;
    }
  }

  int count = 0;
  for (int i = 0; i < tabWidget->count(); ++i) {
    PhotoEditor *editor = qobject_cast<PhotoEditor *>(tabWidget->widget(i));
    if (editor) {
      bool dummy;
      QString name =
          getNextFileName(dir, dummy); // Recalcular nombre para cada foto

      cv::Mat img = editor->getProcessedImage();
      if (!img.empty()) {
        QString fullPath = dir.filePath(name);
        cv::imwrite(fullPath.toStdString(), img);
        count++;
      }
    }
  }

  QMessageBox::information(this, "Guardado Masivo",
                           QString("Se han guardado %1 fotos en:\n%2")
                               .arg(count)
                               .arg(dir.absolutePath()));
}

void ScannerApp::closeTab(int index) {
  QWidget *widget = tabWidget->widget(index);
  tabWidget->removeTab(index);
  delete widget;
  if (tabWidget->count() == 0) {
    btnSaveAuto->setEnabled(false);
    btnSaveSelect->setEnabled(false);
  }
}

void ScannerApp::startScan(int stripNumber) {
  int dpi = cmbDpi->currentText().toInt();
  bool isColorNeg = (cmbFilmType->currentIndex() == 1);

  // Bloquear UI
  btnScanStrip1->setEnabled(false);
  btnScanStrip2->setEnabled(false);
  btnSaveAuto->setEnabled(false);
  btnSaveSelect->setEnabled(false);
  cmbDpi->setEnabled(false);
  cmbFilmType->setEnabled(false);

  double x_pos = (stripNumber == 2) ? (2.5 + 37.0) : 2.5;

  lblStatus->setText(
      QString("Escaneando TIRA %1 a %2 DPI...").arg(stripNumber).arg(dpi));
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
    // Restaurar botones
    btnScanStrip1->setEnabled(true);
    btnScanStrip2->setEnabled(true);
    cmbDpi->setEnabled(true);
    cmbFilmType->setEnabled(true);
    return;
  }

  lblStatus->setText("Procesando...");
  QCoreApplication::processEvents();

  try {
    cv::bitwise_not(strip, strip);
    // No hacemos tabWidget->clear() para permitir acumular tiras si se desea,
    // pero si prefieres limpiar, descomenta la siguiente línea:
    tabWidget->clear();

    double offset_Y_mm = 9;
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

        if (cv::countNonZero(cv::mean(photo)) > 0) {
          if (isColorNeg) {
            std::vector<cv::Mat> channels;
            cv::split(photo, channels);
            for (int c = 0; c < 3; c++)
              cv::normalize(channels[c], channels[c], 0, 255, cv::NORM_MINMAX);
            cv::merge(channels, photo);
          } else {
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
  } catch (...) {
    lblStatus->setText("Error de procesado.");
  }

  btnScanStrip1->setEnabled(true);
  btnScanStrip2->setEnabled(true);
  btnSaveAuto->setEnabled(true);
  btnSaveSelect->setEnabled(true);
  cmbDpi->setEnabled(true);
  cmbFilmType->setEnabled(true);
}
