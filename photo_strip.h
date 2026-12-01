#ifndef PHOTO_STRIP_H
#define PHOTO_STRIP_H

// Las fotos abiertas: una tira de miniaturas (abajo), la foto seleccionada en
// grande (centro) y su panel de revelado (derecha). Sustituye a las pestañas
// con la misma interfaz que usaba la ventana (count, widget, tabText,
// currentIndex, addTab, removeTab), así que el resto del código y el
// control remoto no cambian.

#include <QObject>
#include <QString>

class PhotoEditor;
class QListWidget;
#include <QStackedWidget>
class QWidget;

class PhotoStrip : public QObject {
  Q_OBJECT

public:
  explicit PhotoStrip(QObject *parent = nullptr);

  // Widgets que coloca la ventana
  QWidget *view() const { return m_viewPages; }     // foto en grande
  QWidget *panel() const { return m_panelPages; }   // revelado
  QWidget *strip() const;                           // miniaturas

  int count() const;
  QWidget *widget(int index) const; // la PhotoEditor
  QString tabText(int index) const; // nombre ("1-3", "S2", "M1 6x7")
  int currentIndex() const;
  void setCurrentIndex(int index);
  void addTab(PhotoEditor *editor, const QString &name);
  // Quita la foto de la tira (no la destruye)
  void removeTab(int index);

signals:
  void currentChanged(int index);
  // El usuario quiere descartar esa foto (Supr o menú contextual)
  void closeRequested(int index);

private:
  void onRowChanged(int row);
  void updateThumbnail(PhotoEditor *editor);
  void updatePages();

  QStackedWidget *m_viewPages;  // 0: aviso "sin fotos", 1: m_editors
  QStackedWidget *m_editors;
  QStackedWidget *m_panelPages; // 0: aviso, 1: m_panels
  QStackedWidget *m_panels;
  QListWidget *m_list;
};

#endif
