#ifndef SCANNER_APP_H
#define SCANNER_APP_H

#include "sane_scanner.h"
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
    QString error;
  };

  // Escaneo asíncrono. stripNumber: 1 o 2 = tira individual, 0 = ambas.
  void launchScan(int stripNumber, double x_mm, double width_mm);
  void setBusy(bool busy);
  void clearTabs();
  // Corta una tira en 6 fotogramas y los añade como pestañas
  int sliceStrip(const cv::Mat &strip, int stripNum, double px_per_mm,
                 bool isColorNeg, bool halfFrame);
  void updateScanDualLabel();

  // Función auxiliar para procesar una sub-imagen (recorte)
  void processAndAddPhoto(cv::Mat photo, int stripNum, int photoNum,
                          bool isColorNeg);

  QString m_currentSaveDir;
  QString m_cfgDpi = "800"; // valores leídos de ~/.bscanner
  int m_cfgFilmType = 0;
  bool m_cfgHalfFrame = false;
  SaneScanner scanner;

  QFutureWatcher<ScanResult> m_scanWatcher;
  bool m_scanActive = false; // hay un escaneo lanzado sin procesar
  int m_pendingStrip = 0;
  bool m_pendingColorNeg = false;
  bool m_pendingHalfFrame = false;

  QPushButton *btnScanStrip1;
  QPushButton *btnScanStrip2;
  QPushButton *btnScanDual;

  QPushButton *btnSaveAuto;
  QPushButton *btnSaveSelect;

  QComboBox *cmbDpi;
  QComboBox *cmbFilmType;
  QRadioButton *rbFullFrame;
  QRadioButton *rbHalfFrame;

  QLabel *lblStatus;
  QTabWidget *tabWidget;
};

#endif
