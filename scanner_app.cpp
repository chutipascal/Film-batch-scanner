#include "scanner_app.h"
#include "photo_editor.h"
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QButtonGroup>
#include <QMessageBox>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrent>

ScannerApp::ScannerApp() {
  setWindowTitle("Negative Viewer - Epson V600 (Ultimate Edition)");
  resize(1200, 950);

  // 1. CARGAR CONFIGURACIÓN AL INICIO
  loadConfig();

  QVBoxLayout *mainLayout = new QVBoxLayout(this);

  QLabel *lblTitle = new QLabel("Negative Strip Scanning (Production)");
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
  // Resoluciones que admite el backend epv600 con la unidad de transparencias
  cmbDpi->addItems({"400", "800", "1600", "3200"});
  cmbDpi->setMinimumWidth(80);
  scanLayout->addWidget(cmbDpi);

  scanLayout->addSpacing(15);

  QLabel *lblFilm = new QLabel("Type:");
  lblFilm->setStyleSheet("font-weight: bold;");
  scanLayout->addWidget(lblFilm);

  cmbFilmType = new QComboBox();
  cmbFilmType->addItem("Black & White");
  cmbFilmType->addItem("Color (Negative)");
  cmbFilmType->setMinimumWidth(140);
  scanLayout->addWidget(cmbFilmType);

  scanLayout->addSpacing(15);

  // Formato de fotograma: completo (24x36) o medio (18x24, cámaras PEN)
  QLabel *lblFrame = new QLabel("Format:");
  lblFrame->setStyleSheet("font-weight: bold;");
  scanLayout->addWidget(lblFrame);

  rbFullFrame = new QRadioButton("Full frame (24x36)");
  rbHalfFrame = new QRadioButton("Half frame (18x24)");
  QButtonGroup *frameGroup = new QButtonGroup(this);
  frameGroup->addButton(rbFullFrame);
  frameGroup->addButton(rbHalfFrame);
  scanLayout->addWidget(rbFullFrame);
  scanLayout->addWidget(rbHalfFrame);

  scanLayout->addSpacing(20);

  // Botones Individuales
  btnScanStrip1 = new QPushButton("Strip 1");
  connect(btnScanStrip1, &QPushButton::clicked, [this]() { startScan(1); });
  scanLayout->addWidget(btnScanStrip1);

  btnScanStrip2 = new QPushButton("Strip 2");
  connect(btnScanStrip2, &QPushButton::clicked, [this]() { startScan(2); });
  scanLayout->addWidget(btnScanStrip2);

  // Botón Escanear Todo
  btnScanDual = new QPushButton();
  btnScanDual->setStyleSheet(
      "background-color: #E91E63; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px; font-size: 14px;");
  btnScanDual->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  connect(btnScanDual, &QPushButton::clicked, this, &ScannerApp::startScanDual);
  scanLayout->addWidget(btnScanDual);

  mainLayout->addLayout(scanLayout);

  // Restaurar la última resolución y tipo de película usados
  int dpiIdx = cmbDpi->findText(m_cfgDpi);
  if (dpiIdx >= 0)
    cmbDpi->setCurrentIndex(dpiIdx);
  if (m_cfgFilmType >= 0 && m_cfgFilmType < cmbFilmType->count())
    cmbFilmType->setCurrentIndex(m_cfgFilmType);
  (m_cfgHalfFrame ? rbHalfFrame : rbFullFrame)->setChecked(true);
  updateScanDualLabel();
  // Guardar en cuanto el usuario los cambie
  connect(cmbDpi, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this]() { saveConfig(); });
  connect(cmbFilmType, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, [this]() { saveConfig(); });
  connect(rbHalfFrame, &QRadioButton::toggled, this, [this]() {
    updateScanDualLabel();
    saveConfig();
  });

  // --- BARRA INFERIOR (GUARDADO) ---
  QHBoxLayout *saveLayout = new QHBoxLayout();

  btnSaveAuto = new QPushButton("SAVE ALL (Auto)");
  btnSaveAuto->setToolTip("Saves to: " + m_currentSaveDir);
  btnSaveAuto->setStyleSheet(
      "background-color: #4CAF50; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  connect(btnSaveAuto, &QPushButton::clicked, this, &ScannerApp::saveAllAuto);
  btnSaveAuto->setEnabled(false);
  saveLayout->addWidget(btnSaveAuto);

  btnSaveSelect = new QPushButton("SAVE ALL TO...");
  btnSaveSelect->setToolTip("Choose a folder and set it as the default");
  btnSaveSelect->setStyleSheet(
      "background-color: #009688; color: white; font-weight: bold; padding: "
      "10px; border-radius: 5px;");
  connect(btnSaveSelect, &QPushButton::clicked, this,
          &ScannerApp::saveAllSelectDir);
  btnSaveSelect->setEnabled(false);
  saveLayout->addWidget(btnSaveSelect);

  mainLayout->addLayout(saveLayout);

  lblStatus = new QLabel("Status: Ready");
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

  connect(&m_scanWatcher, &QFutureWatcher<ScanResult>::finished, this,
          &ScannerApp::onScanFinished);
}

void ScannerApp::closeEvent(QCloseEvent *event) {
  // El hilo de escaneo usa 'scanner'; no se puede destruir a mitad de lectura.
  if (m_scanActive) {
    QMessageBox::information(this, "Scan in progress",
                             "Wait for the scan to finish before quitting.");
    event->ignore();
    return;
  }
  event->accept();
}

// --- GESTIÓN DE CONFIGURACIÓN ---
// Formato de ~/.bscanner:
//   línea 1: carpeta de destino (compatible con versiones anteriores)
//   resto:   clave=valor  (dpi=1200, film=0|1, frame=full|half)
void ScannerApp::loadConfig() {
  m_currentSaveDir =
      QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);

  QFile file(QDir::home().filePath(".bscanner"));
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    return;

  QTextStream in(&file);
  QString path = in.readLine().trimmed();
  if (!path.isEmpty() && QDir(path).exists())
    m_currentSaveDir = path;

  while (!in.atEnd()) {
    QString line = in.readLine().trimmed();
    int eq = line.indexOf('=');
    if (eq <= 0)
      continue;
    QString key = line.left(eq).trimmed();
    QString val = line.mid(eq + 1).trimmed();
    if (key == "dpi")
      m_cfgDpi = val;
    else if (key == "film")
      m_cfgFilmType = val.toInt();
    else if (key == "frame")
      m_cfgHalfFrame = (val == "half");
  }
}

void ScannerApp::saveConfig() {
  QFile file(QDir::home().filePath(".bscanner"));
  if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    QTextStream out(&file);
    out << m_currentSaveDir << "\n";
    out << "dpi=" << cmbDpi->currentText() << "\n";
    out << "film=" << cmbFilmType->currentIndex() << "\n";
    out << "frame=" << (rbHalfFrame->isChecked() ? "half" : "full") << "\n";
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

void ScannerApp::clearTabs() {
  // QTabWidget::clear() no destruye los widgets: hay que borrarlos a mano o
  // cada PhotoEditor (con su imagen a resolución completa) queda en memoria.
  while (tabWidget->count() > 0) {
    QWidget *widget = tabWidget->widget(0);
    tabWidget->removeTab(0);
    delete widget;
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
  QString filter = "JPEG images (*.jpg)";
  QString fileName = QFileDialog::getSaveFileName(
      this, "Save Photo", QDir(m_currentSaveDir).filePath(suggestedName),
      filter);

  if (fileName.isEmpty())
    return;

  cv::Mat img = senderEditor->getProcessedImage();
  if (!img.empty()) {
    try {
      cv::imwrite(fileName.toStdString(), img);
    } catch (...) {
      QMessageBox::critical(this, "Error", "Error while saving.");
    }
  }
}

void ScannerApp::saveAllAuto() { performBatchSave(m_currentSaveDir); }

void ScannerApp::saveAllSelectDir() {
  QString dir = QFileDialog::getExistingDirectory(
      this, "Select Folder", m_currentSaveDir,
      QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks);
  if (!dir.isEmpty()) {
    m_currentSaveDir = dir;
    saveConfig();
    btnSaveAuto->setToolTip("Saves to: " + m_currentSaveDir);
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
    if (QMessageBox::question(this, "Limit", "Numbering limit reached. Create a new folder?",
                              QMessageBox::Yes | QMessageBox::No) ==
        QMessageBox::Yes) {
      QString newFolderName =
          "Archived_" +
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
      this, "Done",
      QString("Saved %1 photos to:\n%2").arg(count).arg(dir.absolutePath()));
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
        // Salida siempre en 8 bits (aunque el escaneo sea de 16)
        cv::normalize(channels[c], channels[c], 0, 255, cv::NORM_MINMAX,
                      CV_8U);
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
    cv::normalize(photo, photo, 0, 255, cv::NORM_MINMAX, CV_8U);
  }

  QString fileName = QString("Photo_%1-%2.jpg").arg(stripNum).arg(photoNum);
  QString infoText = QString("STRIP %1 - PHOTO %2  |  %3 x %4 px")
                         .arg(stripNum)
                         .arg(photoNum)
                         .arg(photo.cols)
                         .arg(photo.rows);

  PhotoEditor *editor = new PhotoEditor(photo, infoText, fileName);
  connect(editor, &PhotoEditor::saveRequested, this,
          &ScannerApp::saveSinglePhoto);
  tabWidget->addTab(editor, QString("%1-%2").arg(stripNum).arg(photoNum));
}
// --- ESCANEO ---

// Geometría del portanegativos de la V600 (mm)
namespace {
const double kStrip1X_mm = 2.5;    // Posición X de la tira 1
const double kStrip2X_mm = 39.5;   // Posición X de la tira 2
const double kStripW_mm = 24.0;    // Ancho de una tira
const double kDualW_mm = 62.0;     // Ancho escaneado en modo "todo"
const double kOffsetY_mm = 9.0;    // Inicio del primer fotograma

// Geometría de los fotogramas a lo largo de la tira
struct FrameFormat {
  double photoH_mm; // Largo del fotograma en el sentido de la tira
  double gap_mm;    // Separación entre fotogramas
  int perStrip;     // Fotogramas por tira
};
// Full frame: 24x36 mm, paso de 38 mm -> 6 por tira
const FrameFormat kFullFrame = {36.0, 2.0, 6};
// Half frame (Olympus PEN y similares): 18x24 mm, paso de 19 mm (la mitad
// que en full frame) -> 12 por tira. Termina en 9 + 11*19 + 18 = 236 mm,
// dentro de los 240 mm que se escanean.
const FrameFormat kHalfFrame = {18.0, 1.0, 12};
} // namespace

void ScannerApp::updateScanDualLabel() {
  int total = 2 * (rbHalfFrame->isChecked() ? kHalfFrame : kFullFrame).perStrip;
  btnScanDual->setText(QString("🚀 SCAN %1 PHOTOS (All)").arg(total));
}

void ScannerApp::setBusy(bool busy) {
  btnScanStrip1->setEnabled(!busy);
  btnScanStrip2->setEnabled(!busy);
  btnScanDual->setEnabled(!busy);
  cmbDpi->setEnabled(!busy);
  cmbFilmType->setEnabled(!busy);
  rbFullFrame->setEnabled(!busy);
  rbHalfFrame->setEnabled(!busy);

  bool canSave = !busy && tabWidget->count() > 0;
  btnSaveAuto->setEnabled(canSave);
  btnSaveSelect->setEnabled(canSave);
}

void ScannerApp::launchScan(int stripNumber, double x_mm, double width_mm) {
  if (m_scanActive)
    return;
  m_scanActive = true;

  int dpi = cmbDpi->currentText().toInt();
  m_pendingStrip = stripNumber;
  m_pendingColorNeg = (cmbFilmType->currentIndex() == 1);
  m_pendingHalfFrame = rbHalfFrame->isChecked();

  setBusy(true);
  if (stripNumber == 0) {
    lblStatus->setText("Scanning FULL AREA (this will take a while)...");
  } else {
    lblStatus->setText(QString("Scanning strip %1...").arg(stripNumber));
  }
  lblStatus->setStyleSheet("color: magenta; font-weight: bold;");

  // El escaneo (bloqueante) se hace en un hilo aparte para no congelar la UI
  SaneScanner *sc = &scanner;
  m_scanWatcher.setFuture(QtConcurrent::run([sc, dpi, x_mm, width_mm]() {
    ScanResult r;
    try {
      r.image = sc->scan_strip(dpi, x_mm, width_mm, r.error);
    } catch (const std::exception &e) {
      r.image = cv::Mat();
      r.error = QString("Scan error: %1").arg(e.what());
    } catch (...) {
      r.image = cv::Mat();
      r.error = "Unknown scan error.";
    }
    return r;
  }));
}

void ScannerApp::startScan(int stripNumber) {
  double x_pos = (stripNumber == 2) ? kStrip2X_mm : kStrip1X_mm;
  launchScan(stripNumber, x_pos, kStripW_mm);
}

void ScannerApp::startScanDual() { launchScan(0, kStrip1X_mm, kDualW_mm); }

int ScannerApp::sliceStrip(const cv::Mat &strip, int stripNum,
                           double px_per_mm, bool isColorNeg,
                           bool halfFrame) {
  const FrameFormat &fmt = halfFrame ? kHalfFrame : kFullFrame;
  int added = 0;
  for (int i = 0; i < fmt.perStrip; ++i) {
    double y_mm = kOffsetY_mm + (i * (fmt.photoH_mm + fmt.gap_mm));
    int y_px = (int)(y_mm * px_per_mm);
    int h_px = (int)(fmt.photoH_mm * px_per_mm);
    if (y_px + h_px <= strip.rows) {
      cv::Rect r(0, y_px, strip.cols, h_px);
      int before = tabWidget->count();
      processAndAddPhoto(strip(r).clone(), stripNum, i + 1, isColorNeg);
      added += tabWidget->count() - before;
    }
  }
  return added;
}

void ScannerApp::onScanFinished() {
  // Ojo: el watcher también emite finished() al asignarle un QFuture vacío,
  // y processEvents() más abajo podría reentrar aquí. Solo se atiende el
  // primer finished() de cada escaneo lanzado.
  if (!m_scanActive)
    return;
  m_scanActive = false;

  ScanResult result = m_scanWatcher.result();
  // Liberar la imagen guardada en el QFuture (puede ocupar >1 GB)
  m_scanWatcher.setFuture(QFuture<ScanResult>());

  if (result.image.empty()) {
    lblStatus->setText("Scan failed.");
    lblStatus->setStyleSheet("color: red; font-weight: bold;");
    setBusy(false);
    QMessageBox::critical(this, "Error",
                          result.error.isEmpty() ? "Scan error."
                                                 : result.error);
    return;
  }

  lblStatus->setText("Processing...");
  QCoreApplication::processEvents();

  cv::Mat &img = result.image;
  cv::bitwise_not(img, img);

  int added = 0;
  if (m_pendingStrip == 0) {
    // Modo dual: una sola imagen con las dos tiras
    clearTabs();
    double px_per_mm = (double)img.cols / kDualW_mm;
    int w_strip_px = (int)(kStripW_mm * px_per_mm);
    int xs[2] = {0, (int)((kStrip2X_mm - kStrip1X_mm) * px_per_mm)};
    for (int s = 0; s < 2; ++s) {
      if (xs[s] + w_strip_px <= img.cols) {
        cv::Mat strip = img(cv::Rect(xs[s], 0, w_strip_px, img.rows));
        added += sliceStrip(strip, s + 1, px_per_mm, m_pendingColorNeg,
                            m_pendingHalfFrame);
      }
    }
  } else {
    double px_per_mm = (double)img.cols / kStripW_mm;
    added = sliceStrip(img, m_pendingStrip, px_per_mm, m_pendingColorNeg,
                       m_pendingHalfFrame);
  }

  lblStatus->setText(QString("%1 photos ready.").arg(added));
  lblStatus->setStyleSheet("color: green; font-weight: bold;");
  setBusy(false);
}
