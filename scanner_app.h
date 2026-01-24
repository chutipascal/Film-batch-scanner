#ifndef SCANNER_APP_H
#define SCANNER_APP_H

// ... (Includes igual) ...
#include "sane_scanner.h"
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QTabWidget>
#include <QWidget>

class ScannerApp : public QWidget {
  Q_OBJECT

public:
  ScannerApp();

private slots:
  void startScan(int stripNumber);
  void startScanDual(); // <--- NUEVA FUNCIÓN: Escanear todo
  void closeTab(int index);

  void saveAllAuto();
  void saveAllSelectDir();
  void saveSinglePhoto();

private:
  void loadConfig();
  void saveConfig();
  void performBatchSave(QString targetDir);
  QString getNextFileName(const QDir &dir, bool &limitReached);

  // Función auxiliar para procesar una sub-imagen (recorte)
  void processAndAddPhoto(cv::Mat photo, int stripNum, int photoNum,
                          bool isColorNeg);

  QString m_currentSaveDir;
  SaneScanner scanner;

  QPushButton *btnScanStrip1;
  QPushButton *btnScanStrip2;
  QPushButton *btnScanDual; // <--- NUEVO BOTÓN

  QPushButton *btnSaveAuto;
  QPushButton *btnSaveSelect;

  QComboBox *cmbDpi;
  QComboBox *cmbFilmType;

  QLabel *lblStatus;
  QTabWidget *tabWidget;
};

#endif
