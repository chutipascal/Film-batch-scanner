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

  // Funciones de guardado
  void saveAllAuto();      // Botón 1: Usa ruta guardada
  void saveAllSelectDir(); // Botón 2: Elige ruta y actualiza defecto
  void saveSinglePhoto();  // Botón individual (con diálogo)

private:
  // --- LÓGICA DE ARCHIVOS ---
  void loadConfig(); // Leer $HOME/.bscanner
  void saveConfig(); // Escribir $HOME/.bscanner
  void
  performBatchSave(QString targetDir); // La lógica común de guardado masivo
  QString getNextFileName(const QDir &dir,
                          bool &limitReached); // Calcular SCNxxxxxx

  QString m_currentSaveDir; // Ruta actual por defecto

  // --- GUI ---
  SaneScanner scanner;

  QPushButton *btnScanStrip1;
  QPushButton *btnScanStrip2;

  QPushButton *btnSaveAuto;   // Botón Guardar Rápido
  QPushButton *btnSaveSelect; // Botón Guardar En...

  QComboBox *cmbDpi;
  QComboBox *cmbFilmType;

  QLabel *lblStatus;
  QTabWidget *tabWidget;
};

#endif
