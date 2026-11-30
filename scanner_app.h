#ifndef SCANNER_APP_H
#define SCANNER_APP_H

#include "sane_scanner.h"
#include <QCheckBox>
#include <QComboBox>
#include <QFutureWatcher>
#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QWidget>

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
  void processAndAddPhoto(cv::Mat photo, int stripNum, int photoNum, int kind,
                          bool dust, double dpi, bool overscan);

  QString m_currentSaveDir;
  QString m_cfgDpi = "800"; // valores leídos de ~/.bscanner
  int m_cfgFilmType = 0;
  bool m_cfgHalfFrame = false;
  bool m_want16Bit = false; // preferencia del usuario (aunque esté en gris)
  bool m_wantDust = false;
  bool m_wantDetect = true;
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
  bool m_pendingDust = false;
  bool m_pendingDetect = true;
  double m_pendingWidthMm = 24.0;

  QPushButton *btnScanStrip1;
  QPushButton *btnScanStrip2;
  QPushButton *btnScanDual;
  QPushButton *btnDetect;

  QPushButton *btnSaveAuto;
  QPushButton *btnSaveSelect;

  QComboBox *cmbDpi;
  QComboBox *cmbFilmType;
  QRadioButton *rbFullFrame;
  QRadioButton *rbHalfFrame;
  QCheckBox *chk16Bit;
  QCheckBox *chkDust;
  QCheckBox *chkDetect;
  QLabel *lblDevice;

  QLabel *lblStatus;
  QTabWidget *tabWidget;
};

#endif
