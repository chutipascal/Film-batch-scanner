#ifndef SCANNER_APP_H
#define SCANNER_APP_H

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
  void closeTab(int index);
  void saveAllPhotos();
  void saveSinglePhoto();

private:
  SaneScanner scanner;

  QPushButton *btnScanStrip1;
  QPushButton *btnScanStrip2;
  QPushButton *btnSaveAll;

  QComboBox *cmbDpi;
  QComboBox *cmbFilmType; // <--- NUEVO SELECTOR

  QLabel *lblStatus;
  QTabWidget *tabWidget;
};

#endif
