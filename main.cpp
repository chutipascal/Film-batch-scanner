#include "scanner_app.h"
#include <QApplication>
#include <QIcon>
#include <QPalette>
#include <QStyleFactory>

// Tema oscuro neutro, como en los programas de revelado: el gris no altera
// cómo se perciben el color y el brillo de las fotos. Un solo color de
// acento (azul) para la acción principal y la selección.
static void applyDarkTheme(QApplication &app) {
  app.setStyle(QStyleFactory::create("Fusion"));

  const QColor window(0x2b, 0x2b, 0x2b), base(0x23, 0x23, 0x23),
      button(0x3a, 0x3a, 0x3a), text(0xdc, 0xdc, 0xdc),
      disabled(0x70, 0x70, 0x70), accent(0x3f, 0x7f, 0xc6);
  QPalette p;
  p.setColor(QPalette::Window, window);
  p.setColor(QPalette::WindowText, text);
  p.setColor(QPalette::Base, base);
  p.setColor(QPalette::AlternateBase, window);
  p.setColor(QPalette::ToolTipBase, button);
  p.setColor(QPalette::ToolTipText, text);
  p.setColor(QPalette::Text, text);
  p.setColor(QPalette::Button, button);
  p.setColor(QPalette::ButtonText, text);
  p.setColor(QPalette::BrightText, Qt::white);
  p.setColor(QPalette::Highlight, accent);
  p.setColor(QPalette::HighlightedText, Qt::white);
  p.setColor(QPalette::Link, accent.lighter(130));
  for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
    p.setColor(QPalette::Disabled, role, disabled);
  app.setPalette(p);

  app.setStyleSheet(R"(
    QWidget#sidePanel { background: #303030; }
    QWidget#bottomBar { background: #262626; }
    QStackedWidget#viewArea, QLabel#photoView { background: #1b1b1b; }
    QLabel#sectionTitle {
      color: #8c8c8c; font-weight: bold; font-size: 11px;
      padding-top: 10px; padding-bottom: 2px;
    }
    QLabel#placeholder { color: #7a7a7a; font-size: 14px; padding: 20px; }
    QLabel#photoTitle { font-size: 15px; font-weight: bold; }
    QLabel#photoInfo, QLabel#deviceLabel { color: #8c8c8c; }
    QLabel#sliderValue { color: #b0b0b0; }
    QPushButton, QToolButton {
      background: #3a3a3a; border: 1px solid #484848; border-radius: 4px;
      padding: 6px 12px;
    }
    QPushButton:hover, QToolButton:hover { background: #444444; }
    QPushButton:pressed, QToolButton:pressed { background: #2f2f2f; }
    QPushButton:disabled, QToolButton:disabled {
      color: #6a6a6a; background: #313131; border-color: #3a3a3a;
    }
    QPushButton#primary {
      background: #3f7fc6; border: none; color: white; font-weight: bold;
      padding: 8px 14px;
    }
    QPushButton#primary:hover { background: #4a8bd3; }
    QPushButton#primary:disabled { background: #2c4560; color: #8a97a6; }
    QGroupBox {
      border: 1px solid #444444; border-radius: 4px; margin-top: 14px;
      padding: 8px 6px 4px 6px;
    }
    QGroupBox::title {
      subcontrol-origin: margin; left: 8px; padding: 0 4px; color: #8c8c8c;
    }
    QListWidget#filmstrip { background: #1e1e1e; border: none; padding: 4px; }
    QListWidget#filmstrip::item { color: #b0b0b0; border-radius: 4px; padding: 4px; }
    QListWidget#filmstrip::item:selected { background: #3f7fc6; color: white; }
    QProgressBar { background: #3a3a3a; border: none; border-radius: 3px; }
    QProgressBar::chunk { background: #3f7fc6; border-radius: 3px; }
    QSplitter::handle { background: #1f1f1f; width: 2px; }
    QCheckBox::indicator, QRadioButton::indicator {
      width: 13px; height: 13px; border: 1px solid #707070; background: #262626;
    }
    QCheckBox::indicator { border-radius: 3px; }
    QRadioButton::indicator { border-radius: 7px; }
    QCheckBox::indicator:hover, QRadioButton::indicator:hover { border-color: #9a9a9a; }
    QCheckBox::indicator:checked, QRadioButton::indicator:checked {
      background: #3f7fc6; border-color: #5d97d6;
    }
    QCheckBox::indicator:disabled, QRadioButton::indicator:disabled {
      border-color: #484848; background: #2c2c2c;
    }
    QCheckBox::indicator:checked:disabled, QRadioButton::indicator:checked:disabled {
      background: #2c4560;
    }
  )");
}

int main(int argc, char *argv[]) {
  QApplication app(argc, argv);
  applyDarkTheme(app);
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
