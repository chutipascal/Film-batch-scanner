#include "scanner_app.h"
#include <QApplication>

int main(int argc, char *argv[]) {
  QApplication app(argc, argv);
  ScannerApp window;
  window.show();
  return app.exec();
}
