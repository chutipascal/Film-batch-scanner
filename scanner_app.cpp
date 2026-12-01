#include "scanner_app.h"
#include "dust_removal.h"
#include "film_frames.h"
#include "photo_editor.h"
#include <map>
#include <unistd.h>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QProcess>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QButtonGroup>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTimer>
#include <QTextStream>
#include <QVBoxLayout>
#include <QSplitter>
#include "photo_strip.h"
#include <QtConcurrent/QtConcurrent>

ScannerApp::ScannerApp() {
  setWindowTitle("Visor V600");
  resize(1400, 900);

  // 1. CARGAR CONFIGURACIÓN AL INICIO
  loadConfig();

  // Título de sección de un panel lateral
  auto section = [](const QString &text) {
    QLabel *l = new QLabel(text.toUpper());
    l->setObjectName("sectionTitle");
    return l;
  };

  // ================= PANEL IZQUIERDO: ESCANEO =================
  QWidget *left = new QWidget();
  left->setObjectName("sidePanel");
  left->setMinimumWidth(250);
  QVBoxLayout *leftLay = new QVBoxLayout(left);

  leftLay->addWidget(section("Film"));
  cmbFilmType = new QComboBox();
  // El orden coincide con FilmKind
  cmbFilmType->addItem("Black & White (negative)");
  cmbFilmType->addItem("Color (negative)");
  cmbFilmType->addItem("Color slide (positive)");
  leftLay->addWidget(cmbFilmType);

  // Formato: 35 mm completo (24x36) o medio (18x24, cámaras PEN), o
  // formato medio 120 (6x4.5, 6x6, 6x7, 6x9; se detecta cada fotograma)
  leftLay->addWidget(section("Format"));
  rbFullFrame = new QRadioButton("35 mm full frame (24x36)");
  rbHalfFrame = new QRadioButton("35 mm half frame (18x24)");
  rbMedium = new QRadioButton("120 medium format (auto)");
  QButtonGroup *frameGroup = new QButtonGroup(this);
  for (QRadioButton *rb : {rbFullFrame, rbHalfFrame, rbMedium}) {
    frameGroup->addButton(rb);
    leftLay->addWidget(rb);
  }

  leftLay->addWidget(section("Scan"));
  QHBoxLayout *dpiRow = new QHBoxLayout();
  dpiRow->addWidget(new QLabel("Resolution"));
  // Se rellena con lo que ofrece el driver (fillDpiCombo)
  cmbDpi = new QComboBox();
  cmbDpi->setMinimumWidth(90);
  dpiRow->addWidget(cmbDpi, 1);
  dpiRow->addWidget(new QLabel("dpi"));
  leftLay->addLayout(dpiRow);

  // Opciones (se ponen en gris si no se pueden usar)
  chk16Bit = new QCheckBox("16-bit color");
  chkDust = new QCheckBox("Remove dust");
  chkDetect = new QCheckBox("Auto-detect frames");
  for (QCheckBox *c : {chk16Bit, chkDust, chkDetect})
    leftLay->addWidget(c);

  leftLay->addSpacing(12);
  QHBoxLayout *stripRow = new QHBoxLayout();
  btnScanStrip1 = new QPushButton("Strip 1");
  connect(btnScanStrip1, &QPushButton::clicked, [this]() { startScan(1); });
  btnScanStrip2 = new QPushButton("Strip 2");
  connect(btnScanStrip2, &QPushButton::clicked, [this]() { startScan(2); });
  stripRow->addWidget(btnScanStrip1);
  stripRow->addWidget(btnScanStrip2);
  leftLay->addLayout(stripRow);

  // Acción principal: escanear todo el portanegativos
  btnScanDual = new QPushButton();
  btnScanDual->setObjectName("primary");
  btnScanDual->setMinimumHeight(42);
  connect(btnScanDual, &QPushButton::clicked, this, &ScannerApp::startScanDual);
  leftLay->addWidget(btnScanDual);

  progress = new QProgressBar();
  progress->setTextVisible(false);
  progress->setMaximumHeight(6);
  progress->setVisible(false);
  leftLay->addWidget(progress);

  lblStatus = new QLabel("Ready");
  lblStatus->setWordWrap(true);
  leftLay->addWidget(lblStatus);

  leftLay->addStretch();

  leftLay->addWidget(section("Scanner"));
  lblDevice = new QLabel();
  lblDevice->setObjectName("deviceLabel");
  lblDevice->setWordWrap(true);
  leftLay->addWidget(lblDevice);
  btnDetect = new QPushButton("Detect scanner");
  btnDetect->setToolTip(
      "Ask the driver again which resolutions and bit depths it offers");
  connect(btnDetect, &QPushButton::clicked, this, &ScannerApp::startDetect);
  leftLay->addWidget(btnDetect);

  // ================= CENTRO Y DERECHA: FOTOS =================
  photos = new PhotoStrip(this);
  connect(photos, &PhotoStrip::closeRequested, this, &ScannerApp::closeTab);

  QWidget *right = new QWidget();
  right->setObjectName("sidePanel");
  right->setMinimumWidth(270);
  QVBoxLayout *rightLay = new QVBoxLayout(right);
  rightLay->addWidget(section("Develop"));
  rightLay->addWidget(photos->panel(), 1);

  // Enviar la foto activa (su RAW) a un programa de revelado
  btnOpenIn = new QToolButton();
  btnOpenIn->setText("Open in...");
  btnOpenIn->setToolButtonStyle(Qt::ToolButtonTextOnly);
  btnOpenIn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
  btnOpenIn->setToolTip(
      "Save the active photo's RAW (the frame as the scanner delivered it) "
      "as SCNnnnnnn.tif in the save folder and open it in RawTherapee or "
      "darktable.");
  btnOpenIn->setPopupMode(QToolButton::InstantPopup);
  QMenu *openMenu = new QMenu(btnOpenIn);
  struct {
    const char *label, *app;
  } editors[] = {{"RawTherapee", "rawtherapee"}, {"darktable", "darktable"}};
  for (auto &ed : editors) {
    QString app = ed.app, label = ed.label;
    QAction *act = openMenu->addAction(label);
    if (editorExecutable(app).isEmpty()) {
      act->setEnabled(false);
      act->setText(label + " (not installed)");
    }
    connect(act, &QAction::triggered, this, [this, app, label]() {
      QString path;
      QString err = sendToEditor(photos->currentIndex(), app, &path);
      if (err.isEmpty()) {
        lblStatus->setText(QString("Sent %1 to %2")
                               .arg(QFileInfo(path).fileName(), label));
        lblStatus->setStyleSheet("color: #81c784;");
      } else {
        QMessageBox::warning(this, "Open in " + label, err);
      }
    });
  }
  btnOpenIn->setMenu(openMenu);
  btnOpenIn->setEnabled(false);
  rightLay->addWidget(btnOpenIn);

  QSplitter *split = new QSplitter(Qt::Horizontal);
  split->addWidget(left);
  split->addWidget(photos->view());
  split->addWidget(right);
  split->setStretchFactor(0, 0);
  split->setStretchFactor(1, 1);
  split->setStretchFactor(2, 0);
  split->setSizes({280, 820, 300});
  for (int i = 0; i < 3; ++i)
    split->setCollapsible(i, false);

  // ================= ABAJO: MINIATURAS Y GUARDADO =================
  QWidget *bottom = new QWidget();
  bottom->setObjectName("bottomBar");
  QHBoxLayout *bottomLay = new QHBoxLayout(bottom);
  bottomLay->addWidget(photos->strip(), 1);

  QVBoxLayout *saveLay = new QVBoxLayout();
  btnSaveAuto = new QPushButton("Save all");
  btnSaveAuto->setObjectName("primary");
  btnSaveAuto->setToolTip("Saves to: " + m_currentSaveDir);
  connect(btnSaveAuto, &QPushButton::clicked, this, &ScannerApp::saveAllAuto);
  btnSaveAuto->setEnabled(false);
  saveLay->addWidget(btnSaveAuto);

  btnSaveSelect = new QPushButton("Save all to...");
  btnSaveSelect->setToolTip("Choose a folder and set it as the default");
  connect(btnSaveSelect, &QPushButton::clicked, this,
          &ScannerApp::saveAllSelectDir);
  btnSaveSelect->setEnabled(false);
  saveLay->addWidget(btnSaveSelect);

  chkSaveRaw = new QCheckBox("Also save RAW (TIFF)");
  chkSaveRaw->setToolTip(
      "Next to each SCNnnnnnn.jpg, also write SCNnnnnnn.tif: the frame as "
      "the scanner delivered it, lossless and with the scan's bit depth "
      "(16-bit if scanned in 16-bit), without levels, dust removal or "
      "adjustments. Only rotation and mirror are applied.");
  chkSaveRaw->setChecked(m_wantRaw);
  connect(chkSaveRaw, &QCheckBox::toggled, this, [this](bool on) {
    m_wantRaw = on;
    saveConfig();
  });
  saveLay->addWidget(chkSaveRaw);
  saveLay->addStretch();
  bottomLay->addLayout(saveLay);

  QVBoxLayout *mainLayout = new QVBoxLayout(this);
  mainLayout->setContentsMargins(0, 0, 0, 0);
  mainLayout->setSpacing(0);
  mainLayout->addWidget(split, 1);
  mainLayout->addWidget(bottom);

  // Restaurar la última configuración usada
  fillDpiCombo();
  if (m_cfgFilmType >= 0 && m_cfgFilmType < cmbFilmType->count())
    cmbFilmType->setCurrentIndex(m_cfgFilmType);
  (m_cfgFrame == 2 ? rbMedium : m_cfgFrame == 1 ? rbHalfFrame : rbFullFrame)
      ->setChecked(true);
  updateScanDualLabel();
  // Guardar en cuanto el usuario los cambie
  connect(cmbDpi, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          [this]() {
            m_cfgDpi = cmbDpi->currentText();
            updateOptionStates();
            saveConfig();
          });
  connect(chk16Bit, &QCheckBox::toggled, this, [this](bool on) {
    if (chk16Bit->isEnabled()) {
      m_want16Bit = on;
      updateOptionStates(); // cambia el tamaño del escaneo
      saveConfig();
    }
  });
  connect(chkDust, &QCheckBox::toggled, this, [this](bool on) {
    if (chkDust->isEnabled()) {
      m_wantDust = on;
      saveConfig();
    }
  });
  connect(chkDetect, &QCheckBox::toggled, this, [this](bool on) {
    if (chkDetect->isEnabled()) {
      m_wantDetect = on;
      saveConfig();
    }
  });
  connect(cmbFilmType, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, [this]() {
            updateScanDualLabel();
            updateOptionStates();
            saveConfig();
          });
  for (QRadioButton *rb : {rbHalfFrame, rbMedium})
    connect(rb, &QRadioButton::toggled, this, [this]() {
      updateScanDualLabel();
      updateOptionStates();
      saveConfig();
    });

  connect(&m_scanWatcher, &QFutureWatcher<ScanResult>::finished, this,
          &ScannerApp::onScanFinished);
  connect(&m_detectWatcher, &QFutureWatcher<DetectResult>::finished, this,
          &ScannerApp::onDetectFinished);

  updateOptionStates();

  // Control remoto para el servidor MCP (socket Unix local, solo el usuario)
  m_remote = new RemoteControl(
      [this](const QString &cmd, const QJsonObject &args,
             RemoteControl::Reply reply) { handleRemote(cmd, args, reply); },
      this);
  if (m_remote->start(&m_remoteError))
    lblDevice->setToolTip("Remote control (MCP) listening on " +
                          m_remote->socketPath());
  else
    lblDevice->setToolTip("Remote control (MCP) not available: " +
                          m_remoteError);

  // Preguntar al driver qué ofrece, ya con la ventana en pantalla
  QTimer::singleShot(0, this, &ScannerApp::startDetect);
}

void ScannerApp::closeEvent(QCloseEvent *event) {
  // El hilo de escaneo usa 'scanner'; no se puede destruir a mitad de lectura.
  if (m_scanActive || m_detectActive) {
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
//   resto:   clave=valor  (dpi=1200, film=0|1|2, frame=full|half,
//            depth=8|16, dust=0|1, detect=0|1, raw=0|1)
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
      m_cfgFrame = (val == "medium") ? 2 : (val == "half") ? 1 : 0;
    else if (key == "depth")
      m_want16Bit = (val == "16");
    else if (key == "dust")
      m_wantDust = (val == "1");
    else if (key == "detect")
      m_wantDetect = (val != "0");
    else if (key == "raw")
      m_wantRaw = (val == "1");
  }
}

void ScannerApp::saveConfig() {
  QFile file(QDir::home().filePath(".bscanner"));
  if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
    QTextStream out(&file);
    out << m_currentSaveDir << "\n";
    out << "dpi=" << m_cfgDpi << "\n";
    out << "film=" << cmbFilmType->currentIndex() << "\n";
    out << "frame="
        << (rbMedium->isChecked()      ? "medium"
            : rbHalfFrame->isChecked() ? "half"
                                       : "full")
        << "\n";
    out << "depth=" << (m_want16Bit ? 16 : 8) << "\n";
    out << "dust=" << (m_wantDust ? 1 : 0) << "\n";
    out << "detect=" << (m_wantDetect ? 1 : 0) << "\n";
    out << "raw=" << (m_wantRaw ? 1 : 0) << "\n";
  }
}

// --- GESTIÓN DE PESTAÑAS ---
void ScannerApp::closeTab(int index) {
  QWidget *widget = photos->widget(index);
  photos->removeTab(index);
  delete widget;
  if (photos->count() == 0) {
    btnSaveAuto->setEnabled(false);
    btnSaveSelect->setEnabled(false);
    btnOpenIn->setEnabled(false);
  }
}

void ScannerApp::clearTabs() {
  // QTabWidget::clear() no destruye los widgets: hay que borrarlos a mano o
  // cada PhotoEditor (con su imagen a resolución completa) queda en memoria.
  while (photos->count() > 0) {
    QWidget *widget = photos->widget(0);
    photos->removeTab(0);
    delete widget;
  }
}

// --- LÓGICA DE NOMBRES ---
QString ScannerApp::getNextFileName(const QDir &dir, bool &limitReached) {
  limitReached = false;
  QStringList filters;
  // También los .tif: un RAW enviado a un programa de revelado ocupa su
  // número aunque no tenga JPEG
  filters << "SCN*.jpg" << "SCN*.tif";
  dir.refresh();
  QStringList files = dir.entryList(filters, QDir::Files);

  int maxNum = 0;
  QRegularExpression re("^SCN(\\d+)\\.(jpg|tif)$");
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
      return;
    }
  }
  // RAW al lado, con el mismo nombre y extensión .tif
  if (chkSaveRaw->isChecked()) {
    QFileInfo fi(fileName);
    QString rawPath = QDir(fi.path()).filePath(fi.completeBaseName() + ".tif");
    if (!writeRaw(senderEditor, rawPath))
      QMessageBox::warning(this, "Error", "Could not save the RAW file " +
                                              rawPath);
  }
}

QString ScannerApp::editorExecutable(const QString &app) {
  QString exe = QStandardPaths::findExecutable(app);
  // Instalado como snap y lanzado sin /snap/bin en el PATH
  if (exe.isEmpty() && QFileInfo::exists("/snap/bin/" + app))
    exe = "/snap/bin/" + app;
  return exe;
}

QString ScannerApp::sendToEditor(int index, const QString &app,
                                 QString *path, bool processed) {
  PhotoEditor *e = qobject_cast<PhotoEditor *>(photos->widget(index));
  if (!e)
    return "there is no photo selected";
  QString exe = editorExecutable(app);
  if (exe.isEmpty())
    return app + " is not installed";
  if (!processed && e->rawImage().empty())
    return "this photo has no RAW image";
  // En la carpeta de guardado (no en /tmp): el programa guarda su revelado
  // al lado, y darktable como snap solo puede abrir ficheros de la carpeta
  // personal
  QDir dir(m_currentSaveDir);
  if (!dir.exists())
    return "the save folder does not exist: " + m_currentSaveDir;
  bool limit = false;
  QString name = getNextFileName(dir, limit);
  if (limit)
    return "numbering limit (SCN999999) reached in " + dir.absolutePath();
  QString tif = dir.filePath(name.left(name.size() - 4) + ".tif");
  bool ok;
  if (processed) {
    // La foto como se ve en la pestaña (niveles, polvo, ajustes), sin pérdida
    cv::Mat img = e->getProcessedImage();
    try {
      ok = !img.empty() && cv::imwrite(tif.toStdString(), img);
    } catch (...) {
      ok = false;
    }
  } else {
    ok = writeRaw(e, tif);
  }
  if (!ok)
    return "could not write " + tif;
  if (!QProcess::startDetached(exe, {tif}))
    return QString("saved %1, but could not start %2").arg(tif, exe);
  if (path)
    *path = tif;
  return QString();
}

bool ScannerApp::writeRaw(PhotoEditor *editor, const QString &path) {
  const cv::Mat &raw = editor->rawImage();
  if (raw.empty())
    return false;
  try {
    return cv::imwrite(path.toStdString(), raw);
  } catch (...) {
    return false;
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

// Sin diálogos: lo usan el guardado normal y el control remoto
QStringList ScannerApp::saveAllTo(QDir dir, PhotoEditor *only,
                                  QString *error, bool raw) {
  QStringList saved;
  for (int i = 0; i < photos->count(); ++i) {
    PhotoEditor *editor = qobject_cast<PhotoEditor *>(photos->widget(i));
    if (!editor || (only && editor != only))
      continue;
    bool limit = false;
    QString name = getNextFileName(dir, limit);
    if (limit) {
      if (error)
        *error = "numbering limit (SCN999999) reached in " + dir.absolutePath();
      break;
    }
    cv::Mat img = editor->getProcessedImage();
    QString path = dir.filePath(name);
    bool ok = false;
    try {
      ok = !img.empty() && cv::imwrite(path.toStdString(), img);
    } catch (...) {
      ok = false;
    }
    if (!ok) {
      if (error)
        *error = "could not write " + path;
      break;
    }
    saved << path;
    if (raw) {
      // Mismo número que el JPEG: SCNnnnnnn.tif
      QString rawPath = path.left(path.size() - 4) + ".tif";
      if (!writeRaw(editor, rawPath)) {
        if (error)
          *error = "could not write the RAW file " + rawPath;
        break;
      }
      saved << rawPath;
    }
  }
  return saved;
}

void ScannerApp::performBatchSave(QString targetDirPath) {
  if (photos->count() == 0)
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

  QString error;
  int count = saveAllTo(dir, nullptr, &error, chkSaveRaw->isChecked())
                  .filter(QRegularExpression("\\.jpg$"))
                  .size();
  if (!error.isEmpty())
    QMessageBox::warning(this, "Error", "Error while saving: " + error);
  QMessageBox::information(
      this, "Done",
      QString("Saved %1 photos to:\n%2").arg(count).arg(dir.absolutePath()));
}

// --- GEOMETRÍA Y TIPOS DE PELÍCULA ---
namespace {
// Portanegativos de la V600 (mm)
const double kStrip1X_mm = 2.5;   // Posición X de la tira 1
const double kStrip2X_mm = 39.5;  // Posición X de la tira 2
const double kStripW_mm = 24.0;   // Ancho de una tira
const double kDualW_mm = 62.0;    // Ancho escaneado en modo "todo"
const double kStripH_mm = 240.0;  // Largo escaneado de una tira
const double kOffsetY_mm = 9.0;   // Inicio del primer fotograma

// Geometría de los fotogramas a lo largo de la tira (si no se detectan)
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

// Índices del selector de tipo de película
enum FilmKind { kBwNegative = 0, kColorNegative = 1, kColorSlide = 2 };

// Formato de un fotograma de 120 por su largo a lo largo de la película
// (el ancho siempre es ~56 mm). Largos nominales; varían algo según la
// cámara. Si no se parece a ninguno: "120".
QString mediumFormatName(double lengthMm) {
  struct {
    const char *name;
    double mm;
  } formats[] = {{"6x4.5", 41.5}, {"6x6", 56.0}, {"6x7", 69.5},
                 {"6x8", 76.0},   {"6x9", 84.0}};
  const char *best = "120";
  double bestDiff = 6.0; // tolerancia
  for (auto &f : formats) {
    double d = std::fabs(lengthMm - f.mm);
    if (d < bestDiff) {
      bestDiff = d;
      best = f.name;
    }
  }
  return best;
}

// Bytes que ocupa en memoria un escaneo de w_mm x h_mm
double scanBytes(double w_mm, double h_mm, int dpi, int depth) {
  double w = w_mm / 25.4 * dpi, h = h_mm / 25.4 * dpi;
  return w * h * 3 * (depth / 8);
}

// Memoria máxima para la imagen escaneada: un tercio de la RAM, porque al
// procesarla se necesita otra copia para los fotogramas, más las de trabajo.
double scanMemoryLimit() {
  long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGE_SIZE);
  if (pages <= 0 || page <= 0)
    return 4e9;
  return (double)pages * page / 3.0;
}

QString gb(double bytes) { return QString::number(bytes / 1e9, 'f', 1) + " GB"; }
} // namespace

// --- PROCESADO DE UN FOTOGRAMA ---
void ScannerApp::processAndAddPhoto(cv::Mat photo, int stripNum, int photoNum,
                                    int kind, bool dust, double dpi,
                                    bool overscan,
                                    const QString &mediumFormat) {
  if (photo.empty() || photo.cols < 50 || photo.rows < 50)
    return;

  // Recorte de seguridad (4%) solo con posiciones fijas: los fotogramas
  // detectados ya vienen recortados al borde de la imagen
  if (overscan) {
    int marginX = photo.cols * 0.04;
    int marginY = photo.rows * 0.04;
    photo = photo(cv::Rect(marginX, marginY, photo.cols - 2 * marginX,
                           photo.rows - 2 * marginY))
                .clone();
  }

  // Aseguramos que siempre tenga 3 canales para evitar crashes
  if (photo.channels() == 1)
    cv::cvtColor(photo, photo, cv::COLOR_GRAY2BGR);

  // Todo el procesado en coma flotante 0..1 (sin perder los 16 bits)
  cv::Mat f;
  photo.convertTo(f, CV_32F,
                  photo.depth() == CV_16U ? 1.0 / 65535.0 : 1.0 / 255.0);
  // RAW: el fotograma tal cual del escáner (8 o 16 bits), sin procesar
  cv::Mat raw = photo;
  photo.release();

  // Polvo: antes de los niveles, que recortan los extremos donde está. En un
  // negativo invertido es más claro que la película; en una diapositiva,
  // más oscuro.
  if (dust)
    f = removeDust(f, dpi, kind != kColorSlide);

  if (kind == kBwNegative) {
    // Blanco y negro: gris puro y niveles sobre el gris
    cv::Mat gray;
    cv::cvtColor(f, gray, cv::COLOR_BGR2GRAY);
    gray = autoLevels(gray, false);
    cv::cvtColor(gray, f, cv::COLOR_GRAY2BGR);
  } else {
    // Negativo color: niveles por canal (quita la dominante que queda tras
    // invertir). Diapositiva: los mismos límites en los tres canales para
    // conservar su color.
    f = autoLevels(f, kind == kColorNegative);
  }

  // 35 mm: el lado largo va a lo largo de la tira, girar para dejarla en
  // horizontal. 120: solo si está en vertical (6x7, 6x9); el 6x4.5 ya está
  // en horizontal y el 6x6 es cuadrado.
  if (mediumFormat.isEmpty() || f.rows > f.cols) {
    cv::rotate(f, f, cv::ROTATE_90_CLOCKWISE);
    cv::rotate(raw, raw, cv::ROTATE_90_CLOCKWISE);
  }
  f.convertTo(photo, CV_8U, 255.0);

  QString fileName, infoText, tabName;
  if (!mediumFormat.isEmpty()) {
    fileName = QString("120_%1_%2.jpg").arg(photoNum).arg(mediumFormat);
    infoText = QString("120 FRAME %1 (%2)").arg(photoNum).arg(mediumFormat);
    tabName = QString("M%1 %2").arg(photoNum).arg(mediumFormat);
  } else if (kind == kColorSlide) {
    fileName = QString("Slide_%1.jpg").arg(photoNum);
    infoText = QString("SLIDE %1").arg(photoNum);
    tabName = QString("S%1").arg(photoNum);
  } else {
    fileName = QString("Photo_%1-%2.jpg").arg(stripNum).arg(photoNum);
    infoText = QString("STRIP %1 - PHOTO %2").arg(stripNum).arg(photoNum);
    tabName = QString("%1-%2").arg(stripNum).arg(photoNum);
  }
  infoText += QString("  |  %1 x %2 px").arg(photo.cols).arg(photo.rows);

  PhotoEditor *editor = new PhotoEditor(photo, infoText, fileName);
  editor->setRawImage(raw);
  connect(editor, &PhotoEditor::saveRequested, this,
          &ScannerApp::saveSinglePhoto);
  photos->addTab(editor, tabName);
}

// --- ESCANEO ---
bool ScannerApp::wholeHolder() const {
  return cmbFilmType->currentIndex() == kColorSlide || rbMedium->isChecked();
}

void ScannerApp::updateScanDualLabel() {
  if (rbMedium->isChecked()) {
    btnScanDual->setText("Scan 120 film (whole holder)");
    return;
  }
  if (cmbFilmType->currentIndex() == kColorSlide) {
    btnScanDual->setText("Scan slides (whole holder)");
    return;
  }
  int total = 2 * (rbHalfFrame->isChecked() ? kHalfFrame : kFullFrame).perStrip;
  btnScanDual->setText(QString("Scan both strips (%1 photos)").arg(total));
}

// --- OPCIONES DISPONIBLES ---
int ScannerApp::currentDepth() const {
  return (chk16Bit->isEnabled() && chk16Bit->isChecked()) ? 16 : 8;
}

void ScannerApp::fillDpiCombo() {
  QSignalBlocker block(cmbDpi);
  cmbDpi->clear();
  for (int r : m_caps.resolutions)
    cmbDpi->addItem(QString::number(r));

  // La resolución guardada, o la más cercana si el driver no la ofrece
  int want = m_cfgDpi.toInt(), best = 0;
  for (int i = 1; i < (int)m_caps.resolutions.size(); ++i)
    if (std::abs(m_caps.resolutions[i] - want) <
        std::abs(m_caps.resolutions[best] - want))
      best = i;
  cmbDpi->setCurrentIndex(best);
}

void ScannerApp::updateOptionStates() {
  if (m_busy)
    return; // setBusy(false) volverá a llamar
  int dpi = cmbDpi->currentText().toInt();
  bool slides = cmbFilmType->currentIndex() == kColorSlide;
  bool medium = rbMedium->isChecked();
  bool whole = slides || medium; // se escanea el portanegativos entero
  double limit = scanMemoryLimit();

  // Tamaño del escaneo más pequeño posible con esta configuración
  double minW = whole ? m_caps.tpuWidthMm : kStripW_mm;
  double minH = whole ? m_caps.tpuHeightMm : kStripH_mm;

  // 16 bits: que el driver lo ofrezca a esta resolución y que el escaneo
  // más pequeño quepa en memoria
  QString why16;
  if (!m_caps.hasDepth(dpi, 16))
    why16 = QString("The driver does not offer 16-bit color at %1 dpi.").arg(dpi);
  else if (scanBytes(minW, minH, dpi, 16) > limit)
    why16 = QString("A 16-bit %1 at %2 dpi needs %3, more than the %4 "
                    "available for scanning.")
                .arg(whole ? "whole holder scan" : "strip")
                .arg(dpi)
                .arg(gb(scanBytes(minW, minH, dpi, 16)))
                .arg(gb(limit));
  {
    QSignalBlocker block(chk16Bit);
    chk16Bit->setEnabled(why16.isEmpty());
    chk16Bit->setChecked(why16.isEmpty() && m_want16Bit);
    chk16Bit->setToolTip(why16.isEmpty()
                             ? "Scan with 16 bits per channel: smoother "
                               "tones when the levels are stretched "
                               "(output is still 8-bit JPEG)."
                             : why16);
  }

  // Polvo: a baja resolución las motas no se distinguen del detalle
  QString whyDust;
  if (slides)
    whyDust = "Dust removal only works on negatives: on slides dust is no "
              "darker than the deepest shadows, so it can't be told apart "
              "from them.";
  else if (dpi < kMinDustDpi)
    whyDust = QString("Dust removal needs at least %1 dpi (best from 1600 dpi).")
                  .arg(kMinDustDpi);
  {
    QSignalBlocker block(chkDust);
    chkDust->setEnabled(whyDust.isEmpty());
    chkDust->setChecked(whyDust.isEmpty() && m_wantDust);
    chkDust->setToolTip(
        whyDust.isEmpty()
            ? "Remove dust specks from each photo (heuristic: only specks "
              "brighter than anything the negative can produce; faint dust "
              "and scratches stay). Slower."
            : whyDust);
  }

  // Detección de fotogramas: siempre en diapositivas y en 120 (no hay
  // posiciones fijas)
  {
    QSignalBlocker block(chkDetect);
    chkDetect->setEnabled(!whole);
    chkDetect->setChecked(whole || m_wantDetect);
    chkDetect->setToolTip(
        whole ? QString("%1 are always detected: there are no fixed positions.")
                    .arg(medium ? "120 frames" : "Slides")
              : "Find each frame in the scan and crop it to the picture. "
                "Unchecked, or if nothing is found, fixed positions are used.");
  }

  // Formato: full/half solo para tiras de 35 mm. 120 vale para negativos y
  // para película positiva (diapositiva sin montar).
  rbFullFrame->setEnabled(!slides);
  rbHalfFrame->setEnabled(!slides);
  QString whyFrame = slides ? "Not used with mounted 35 mm slides "
                              "(choose 120 medium for 120 slide film)."
                            : "";
  rbFullFrame->setToolTip(whyFrame);
  rbHalfFrame->setToolTip(whyFrame);
  rbMedium->setToolTip(
      "120 film in the medium format holder: the whole holder is scanned and "
      "each frame is detected from its borders; its format (6x4.5, 6x6, 6x7, "
      "6x8, 6x9) is taken from its length along the film.");

  // Botones de escaneo: que tengan sentido y que la imagen quepa en memoria
  int depth = currentDepth();
  struct {
    QPushButton *btn;
    double w, h;
    QString tip;
    bool usable;
  } scans[] = {
      {btnScanStrip1, kStripW_mm, kStripH_mm, "Scan strip 1 only", !whole},
      {btnScanStrip2, kStripW_mm, kStripH_mm, "Scan strip 2 only", !whole},
      {btnScanDual, whole ? m_caps.tpuWidthMm : kDualW_mm,
       whole ? m_caps.tpuHeightMm : kStripH_mm,
       medium   ? "Scan the whole 120 film holder"
       : slides ? "Scan the whole slide holder"
                : "Scan both strips in one pass",
       true}};
  for (auto &s : scans) {
    if (!s.usable) {
      s.btn->setEnabled(false);
      s.btn->setToolTip(QString("Not used with %1: the whole holder is "
                                "scanned.")
                            .arg(medium ? "120 film" : "slides"));
      continue;
    }
    double need = scanBytes(s.w, s.h, dpi, depth);
    bool fits = need <= limit;
    s.btn->setEnabled(fits);
    s.btn->setToolTip(fits ? QString("%1 (%2 in memory)").arg(s.tip).arg(gb(need))
                           : QString("Too large: %1 at %2 dpi, %3-bit needs "
                                     "%4 (limit %5). Lower the resolution or "
                                     "use 8-bit.")
                                 .arg(s.tip)
                                 .arg(dpi)
                                 .arg(depth)
                                 .arg(gb(need))
                                 .arg(gb(limit)));
  }
}

void ScannerApp::setBusy(bool busy) {
  m_busy = busy;
  // Progreso indeterminado mientras se escanea o detecta; al procesar las
  // fotos, onScanFinished pone el avance real
  progress->setVisible(busy);
  if (busy)
    progress->setRange(0, 0);
  btnScanStrip1->setEnabled(!busy);
  btnScanStrip2->setEnabled(!busy);
  btnScanDual->setEnabled(!busy);
  btnDetect->setEnabled(!busy);
  cmbDpi->setEnabled(!busy);
  cmbFilmType->setEnabled(!busy);
  rbFullFrame->setEnabled(!busy);
  rbHalfFrame->setEnabled(!busy);
  rbMedium->setEnabled(!busy);
  if (busy) {
    chk16Bit->setEnabled(false);
    chkDust->setEnabled(false);
    chkDetect->setEnabled(false);
  } else {
    updateOptionStates();
  }

  bool canSave = !busy && photos->count() > 0;
  btnSaveAuto->setEnabled(canSave);
  btnSaveSelect->setEnabled(canSave);
  btnOpenIn->setEnabled(canSave);
}

// --- DETECCIÓN DEL ESCÁNER ---
void ScannerApp::startDetect() {
  if (m_scanActive || m_detectActive)
    return;
  m_detectActive = true;
  setBusy(true);
  lblStatus->setText("Detecting scanner and its options...");
  lblStatus->setStyleSheet("color: #64b5f6;");

  SaneScanner *sc = &scanner;
  m_detectWatcher.setFuture(QtConcurrent::run([sc]() {
    DetectResult r;
    try {
      r.caps = sc->query_caps(r.error);
    } catch (...) {
      r.error = "Unknown error while detecting the scanner.";
    }
    return r;
  }));
}

void ScannerApp::onDetectFinished() {
  if (!m_detectActive)
    return;
  m_detectActive = false;
  DetectResult r = m_detectWatcher.result();
  m_detectWatcher.setFuture(QFuture<DetectResult>());

  if (r.caps.detected) {
    m_caps = r.caps;
    lblDevice->setText(m_caps.device);
    lblStatus->setText("Ready");
    lblStatus->setStyleSheet("");
  } else {
    // Sin escáner: opciones por defecto; el error saldrá al escanear
    m_caps = ScanCaps::defaults();
    lblDevice->setText("No scanner detected (default options)");
    lblStatus->setText("Scanner not detected: " + r.error);
    lblStatus->setStyleSheet("color: #ffb74d;");
  }
  fillDpiCombo();
  setBusy(false);
  finishRemoteDetect();
}

void ScannerApp::launchScan(int stripNumber, double x_mm, double y_mm,
                            double width_mm, double height_mm) {
  if (m_scanActive || m_detectActive)
    return;
  m_scanActive = true;

  int dpi = cmbDpi->currentText().toInt();
  int depth = currentDepth();
  m_pendingStrip = stripNumber;
  m_pendingKind = cmbFilmType->currentIndex();
  m_pendingHalfFrame = rbHalfFrame->isChecked();
  m_pendingMedium = rbMedium->isChecked();
  m_pendingDust = chkDust->isEnabled() && chkDust->isChecked();
  m_pendingDetect = chkDetect->isChecked();
  m_pendingWidthMm = width_mm;
  bool negative = m_pendingKind != kColorSlide;

  setBusy(true);
  if (m_pendingMedium)
    lblStatus->setText("Scanning the 120 FILM HOLDER (this will take a while)...");
  else if (!negative)
    lblStatus->setText("Scanning the SLIDE HOLDER (this will take a while)...");
  else if (stripNumber == 0)
    lblStatus->setText("Scanning FULL AREA (this will take a while)...");
  else
    lblStatus->setText(QString("Scanning strip %1...").arg(stripNumber));
  lblStatus->setStyleSheet("color: #64b5f6;");

  // El escaneo (bloqueante) se hace en un hilo aparte para no congelar la UI
  SaneScanner *sc = &scanner;
  m_scanWatcher.setFuture(QtConcurrent::run(
      [sc, dpi, depth, negative, x_mm, y_mm, width_mm, height_mm]() {
        ScanResult r;
        try {
          r.image = sc->scan_area(dpi, depth, negative, x_mm, y_mm, width_mm,
                                  height_mm, r.invertedByDriver, r.error);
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
  launchScan(stripNumber, x_pos, 0, kStripW_mm, kStripH_mm);
}

void ScannerApp::startScanDual() {
  if (wholeHolder())
    launchScan(0, 0, 0, m_caps.tpuWidthMm, m_caps.tpuHeightMm);
  else
    launchScan(0, kStrip1X_mm, 0, kDualW_mm, kStripH_mm);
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
    lblStatus->setStyleSheet("color: #e57373;");
    setBusy(false);
    QString err = result.error.isEmpty() ? "Scan error." : result.error;
    // Pedido por el MCP: el error va en la respuesta, sin diálogo modal
    if (m_scanRemote)
      finishRemoteScan(err, "");
    else
      QMessageBox::critical(this, "Error", err);
    return;
  }

  lblStatus->setText("Finding frames...");
  QCoreApplication::processEvents();

  cv::Mat &img = result.image;
  bool slides = m_pendingKind == kColorSlide;
  bool medium = m_pendingMedium;
  bool whole = slides || medium; // sin posiciones fijas
  // Qué se ha buscado, para los mensajes
  QString what = medium ? "120 frames" : slides ? "slides" : "photos";
  // epv600 (--film-type "Negative Film") ya entrega el positivo, sin la
  // máscara naranja. Con otros drivers hay que invertir aquí.
  if (!slides && !result.invertedByDriver)
    cv::bitwise_not(img, img);

  const double pxPerMm = (double)img.cols / m_pendingWidthMm;
  const double dpi = pxPerMm * 25.4;

  struct Job {
    cv::Rect rect;
    int strip;
    bool overscan;
    QString mediumFormat;
  };
  std::vector<Job> jobs;
  QString note;

  // 1) Detección (como film-frames.py): portanegativos blanco en negativos
  // invertidos, negro en diapositivas
  if (m_pendingDetect || whole) {
    // Largo mínimo de un fotograma: 18 mm en half frame, 41,5 mm en 6x4.5
    double minFrame = medium ? 30.0 : (!slides && m_pendingHalfFrame) ? 12.0
                                                                      : 20.0;
    for (const DetectedFrame &d : detectFrames(img, dpi, !slides, minFrame)) {
      if (medium) {
        jobs.push_back({d.rect, 0, false,
                        mediumFormatName(d.rect.height / pxPerMm)});
        continue;
      }
      int strip;
      if (slides)
        strip = 0;
      else if (m_pendingStrip != 0)
        strip = m_pendingStrip;
      else {
        // Por la posición: entre las dos tiras está la frontera
        double cx = (d.rect.x + d.rect.width / 2.0) / pxPerMm;
        strip = cx < (kStrip2X_mm - kStrip1X_mm + kStripW_mm) / 2 ? 1 : 2;
      }
      jobs.push_back({d.rect, strip, false, QString()});
    }
    if (jobs.empty() && !whole)
      note = " Frames not detected: fixed positions used.";
  }

  // 2) Posiciones fijas del portanegativos (solo tiras de negativos)
  if (jobs.empty() && !whole) {
    const FrameFormat &fmt = m_pendingHalfFrame ? kHalfFrame : kFullFrame;
    int wpx = (int)(kStripW_mm * pxPerMm);
    std::vector<std::pair<int, int>> strips; // x en px, número de tira
    if (m_pendingStrip == 0)
      strips = {{0, 1}, {(int)((kStrip2X_mm - kStrip1X_mm) * pxPerMm), 2}};
    else
      strips = {{0, m_pendingStrip}};
    for (auto &st : strips) {
      if (st.first + wpx > img.cols)
        continue;
      for (int i = 0; i < fmt.perStrip; ++i) {
        int y = (int)((kOffsetY_mm + i * (fmt.photoH_mm + fmt.gap_mm)) * pxPerMm);
        int h = (int)(fmt.photoH_mm * pxPerMm);
        if (y + h <= img.rows)
          jobs.push_back(
              {cv::Rect(st.first, y, wpx, h), st.second, true, QString()});
      }
    }
  }

  if (jobs.empty()) {
    lblStatus->setText("No " + what + " found.");
    lblStatus->setStyleSheet("color: #e57373;");
    setBusy(false);
    QString msg =
        medium   ? "No 120 frames were found in the scan. Is the medium "
                   "format holder in place with the film in it?"
        : slides ? "No slides were found in the scan. Is the "
                   "slide holder in place and the slides inserted?"
                 : "No photos were found in the scan.";
    if (m_scanRemote)
      finishRemoteScan(msg, "");
    else
      QMessageBox::warning(this, "Nothing found", msg);
    return;
  }

  // Escaneo del portanegativos entero (ambas tiras o diapositivas): sustituye
  // a lo anterior. Una tira suelta se añade.
  if (m_pendingStrip == 0)
    clearTabs();

  std::map<int, int> counters;
  int added = 0;
  for (size_t i = 0; i < jobs.size(); ++i) {
    progress->setRange(0, (int)jobs.size());
    progress->setValue((int)i);
    lblStatus->setText(QString("Processing photo %1 of %2%3...")
                           .arg(i + 1)
                           .arg(jobs.size())
                           .arg(m_pendingDust ? " (removing dust)" : ""));
    QCoreApplication::processEvents();
    int num = ++counters[jobs[i].strip];
    int before = photos->count();
    processAndAddPhoto(img(jobs[i].rect).clone(), jobs[i].strip, num,
                       m_pendingKind, m_pendingDust, dpi, jobs[i].overscan,
                       jobs[i].mediumFormat);
    added += photos->count() - before;
  }

  lblStatus->setText(QString("%1 %2 ready.%3")
                         .arg(added)
                         .arg(what)
                         .arg(note));
  lblStatus->setStyleSheet(note.isEmpty() ? "color: #81c784;"
                                          : "color: #ffb74d;");
  setBusy(false);
  if (m_scanRemote)
    finishRemoteScan("", note.trimmed());
}
