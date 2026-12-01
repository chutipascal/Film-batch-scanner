#ifndef SCANNER_APP_H
#define SCANNER_APP_H

#include "remote_control.h"
#include "sane_scanner.h"
#include <QCheckBox>
#include <QJsonArray>
#include <QJsonObject>
#include <QComboBox>
#include <QFutureWatcher>
#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QProgressBar>
#include <QToolButton>
#include <QWidget>
#include <vector>

class PhotoEditor;
class PhotoStrip;

class ScannerApp : public QWidget {
  Q_OBJECT

public:
  ScannerApp();

protected:
  void closeEvent(QCloseEvent *event) override;

private slots:
  void startScan(int stripNumber);
  void startScanDual();
  void onScanFinished();
  void startDetect();
  void onDetectFinished();
  void closeTab(int index);

  void saveAllAuto();
  void saveAllSelectDir();
  void saveSinglePhoto();

private:
  void loadConfig();
  void saveConfig();
  void performBatchSave(QString targetDir);
  QString getNextFileName(const QDir &dir, bool &limitReached);
  // Guarda las fotos indicadas (todas si 'only' es nulo) con la numeración
  // SCNnnnnnn.jpg, sin diálogos. raw: además SCNnnnnnn.tif con el fotograma
  // tal cual del escáner. Devuelve las rutas guardadas.
  QStringList saveAllTo(QDir dir, PhotoEditor *only, QString *error,
                        bool raw);
  // Guarda el RAW (TIFF) de una foto; falso si no tiene o no se pudo
  static bool writeRaw(PhotoEditor *editor, const QString &path);

  // Programas externos de revelado a los que se puede enviar una foto
  // ("rawtherapee", "darktable"). Ruta del ejecutable o vacío.
  static QString editorExecutable(const QString &app);
  // Guarda el RAW de la foto 'index' (o, con 'processed', la foto ya
  // procesada con sus ajustes) como SCNnnnnnn.tif en la carpeta de guardado
  // y lo abre con 'app'. Devuelve el error (vacío = bien).
  QString sendToEditor(int index, const QString &app, QString *path,
                       bool processed = false);

  // --- CONTROL REMOTO (MCP), ver remote_commands.cpp ---
  void handleRemote(const QString &cmd, const QJsonObject &args,
                    RemoteControl::Reply reply);
  QJsonObject remoteStatus() const;
  QJsonObject remoteSettings() const;
  QString remoteSetSettings(const QJsonObject &args, QStringList *warnings);
  QJsonObject photoInfo(int index) const;
  QJsonArray photoList() const;
  int findPhoto(const QJsonValue &ref, QString *error) const;
  // Vista previa JPEG de la foto procesada o, con raw, de su RAW
  QString photoJpegBase64(PhotoEditor *editor, int maxSize,
                          bool raw = false) const;
  // Respuestas remotas pendientes de que termine un escaneo / detección
  void finishRemoteScan(const QString &error, const QString &note);
  void finishRemoteDetect();

  RemoteControl *m_remote = nullptr;
  QString m_remoteError; // por qué no está activo el control remoto
  std::vector<RemoteControl::Reply> m_scanReplies;
  std::vector<RemoteControl::Reply> m_detectReplies;
  bool m_scanRemote = false; // el escaneo en curso lo ha pedido el MCP
  // Órdenes recibidas mientras se detecta el escáner (unos segundos): se
  // atienden al terminar en vez de responder "ocupado"
  struct QueuedRemote {
    QString cmd;
    QJsonObject args;
    RemoteControl::Reply reply;
  };
  std::vector<QueuedRemote> m_queuedRemote;

  // Resultado de un escaneo ejecutado en segundo plano
  struct ScanResult {
    cv::Mat image;
    bool invertedByDriver = false;
    QString error;
  };
  // Resultado de la detección del escáner
  struct DetectResult {
    ScanCaps caps;
    QString error;
  };

  // Escaneo asíncrono de una zona (mm). stripNumber: 1 o 2 = tira
  // individual, 0 = portanegativos entero (ambas tiras o diapositivas).
  void launchScan(int stripNumber, double x_mm, double y_mm, double width_mm,
                  double height_mm);
  void setBusy(bool busy);
  void clearTabs();
  void updateScanDualLabel();
  // Rellena el selector de DPI con lo que ofrece el driver
  void fillDpiCombo();
  // Activa/desactiva (en gris) las opciones según la configuración actual
  void updateOptionStates();
  int currentDepth() const;

  // Procesa un fotograma (polvo, niveles, giro) y lo añade como pestaña.
  // kind: índice del selector de tipo de película. overscan: recortar un 4%
  // de borde (posiciones fijas, sin detección).
  // mediumFormat: no vacío = fotograma de 120 ("6x6", "6x7"...): se nombra
  // así y solo se gira si está en vertical.
  void processAndAddPhoto(cv::Mat photo, int stripNum, int photoNum, int kind,
                          bool dust, double dpi, bool overscan,
                          const QString &mediumFormat = QString());
  // Se escanea el portanegativos entero (diapositivas o formato medio)
  bool wholeHolder() const;

  QString m_currentSaveDir;
  QString m_cfgDpi = "800"; // valores leídos de ~/.bscanner
  int m_cfgFilmType = 0;
  int m_cfgFrame = 0; // 0 = full frame, 1 = half frame, 2 = 120 medium
  bool m_want16Bit = false; // preferencia del usuario (aunque esté en gris)
  bool m_wantDust = false;
  bool m_wantDetect = true;
  bool m_wantRaw = false; // guardar también el RAW (TIFF)
  SaneScanner scanner;
  ScanCaps m_caps = ScanCaps::defaults();

  QFutureWatcher<ScanResult> m_scanWatcher;
  QFutureWatcher<DetectResult> m_detectWatcher;
  bool m_scanActive = false;   // hay un escaneo lanzado sin procesar
  bool m_detectActive = false; // hay una detección en curso
  bool m_busy = false;
  int m_pendingStrip = 0;
  int m_pendingKind = 0;
  bool m_pendingHalfFrame = false;
  bool m_pendingMedium = false;
  bool m_pendingDust = false;
  bool m_pendingDetect = true;
  double m_pendingWidthMm = 24.0;

  QPushButton *btnScanStrip1;
  QPushButton *btnScanStrip2;
  QPushButton *btnScanDual;
  QPushButton *btnDetect;

  QPushButton *btnSaveAuto;
  QPushButton *btnSaveSelect;
  QCheckBox *chkSaveRaw;
  QToolButton *btnOpenIn;

  QComboBox *cmbDpi;
  QComboBox *cmbFilmType;
  QRadioButton *rbFullFrame;
  QRadioButton *rbHalfFrame;
  QRadioButton *rbMedium;
  QCheckBox *chk16Bit;
  QCheckBox *chkDust;
  QCheckBox *chkDetect;
  QLabel *lblDevice;

  QLabel *lblStatus;
  PhotoStrip *photos; // miniaturas + foto + revelado
  QProgressBar *progress;
};

#endif
