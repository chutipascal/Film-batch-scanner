#include "scanner_app.h"
#include <QApplication>
#include <QIcon>

int main(int argc, char *argv[]) {
  QApplication app(argc, argv);
  // Icono de la ventana (junto al ejecutable) y nombre del lanzador
  // (visor_v600.desktop, ver install-desktop.sh) para que el escritorio
  // asocie la ventana con su icono
  app.setWindowIcon(
      QIcon(QCoreApplication::applicationDirPath() + "/icons/visor_v600.png"));
  QGuiApplication::setDesktopFileName("visor_v600");
  ScannerApp window;
  window.show();
  return app.exec();
}
