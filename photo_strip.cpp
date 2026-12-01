#include "photo_strip.h"
#include "photo_editor.h"
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QShortcut>
#include <QStackedWidget>

namespace {
const QSize kThumb(150, 100);

QLabel *placeholder(const QString &text) {
  QLabel *l = new QLabel(text);
  l->setObjectName("placeholder");
  l->setAlignment(Qt::AlignCenter);
  l->setWordWrap(true);
  return l;
}
} // namespace

PhotoStrip::PhotoStrip(QObject *parent) : QObject(parent) {
  m_editors = new QStackedWidget();
  m_viewPages = new QStackedWidget();
  m_viewPages->setObjectName("viewArea");
  m_viewPages->addWidget(placeholder(
      "No photos yet.\n\nPut the film holder in the scanner, choose the film "
      "and press Scan."));
  m_viewPages->addWidget(m_editors);

  m_panels = new QStackedWidget();
  m_panelPages = new QStackedWidget();
  m_panelPages->addWidget(
      placeholder("The development controls of the selected photo appear "
                  "here."));
  m_panelPages->addWidget(m_panels);

  m_list = new QListWidget();
  m_list->setObjectName("filmstrip");
  m_list->setViewMode(QListView::IconMode);
  m_list->setFlow(QListView::LeftToRight);
  m_list->setWrapping(false);
  m_list->setMovement(QListView::Static);
  m_list->setResizeMode(QListView::Adjust);
  m_list->setIconSize(kThumb);
  m_list->setGridSize(kThumb + QSize(20, 30));
  m_list->setUniformItemSizes(true);
  m_list->setSelectionMode(QAbstractItemView::SingleSelection);
  m_list->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
  m_list->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_list->setFixedHeight(kThumb.height() + 56);
  m_list->setToolTip("Click a photo to work on it. Delete or right-click to "
                     "discard it.");
  connect(m_list, &QListWidget::currentRowChanged, this,
          &PhotoStrip::onRowChanged);

  // Descartar: tecla Supr o menú contextual
  QShortcut *del = new QShortcut(QKeySequence::Delete, m_list);
  del->setContext(Qt::WidgetShortcut);
  connect(del, &QShortcut::activated, this, [this]() {
    if (m_list->currentRow() >= 0)
      emit closeRequested(m_list->currentRow());
  });
  m_list->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(m_list, &QWidget::customContextMenuRequested, this,
          [this](const QPoint &pos) {
            QListWidgetItem *item = m_list->itemAt(pos);
            if (!item)
              return;
            int row = m_list->row(item);
            QMenu menu;
            QAction *discard = menu.addAction("Discard photo");
            if (menu.exec(m_list->viewport()->mapToGlobal(pos)) == discard)
              emit closeRequested(row);
          });
}

QWidget *PhotoStrip::strip() const { return m_list; }

int PhotoStrip::count() const { return m_editors->count(); }

QWidget *PhotoStrip::widget(int index) const {
  return m_editors->widget(index);
}

QString PhotoStrip::tabText(int index) const {
  QListWidgetItem *item = m_list->item(index);
  return item ? item->text() : QString();
}

int PhotoStrip::currentIndex() const { return m_list->currentRow(); }

void PhotoStrip::setCurrentIndex(int index) {
  m_list->setCurrentRow(index);
  if (QListWidgetItem *item = m_list->item(index))
    m_list->scrollToItem(item);
}

void PhotoStrip::addTab(PhotoEditor *editor, const QString &name) {
  m_editors->addWidget(editor);
  m_panels->addWidget(editor->controlsPanel());
  QListWidgetItem *item = new QListWidgetItem(name);
  item->setTextAlignment(Qt::AlignHCenter);
  item->setSizeHint(kThumb + QSize(14, 26));
  m_list->addItem(item);
  connect(editor, &PhotoEditor::previewChanged, this,
          [this, editor]() { updateThumbnail(editor); });
  if (m_list->currentRow() < 0)
    m_list->setCurrentRow(0);
  updatePages();
}

void PhotoStrip::removeTab(int index) {
  QWidget *w = m_editors->widget(index);
  if (!w)
    return;
  // Primero las vistas, luego la miniatura: al quitar la miniatura cambia
  // la fila actual y las vistas ya deben corresponder
  if (PhotoEditor *e = qobject_cast<PhotoEditor *>(w))
    if (e->controlsPanel())
      m_panels->removeWidget(e->controlsPanel());
  m_editors->removeWidget(w);
  delete m_list->takeItem(index);
  onRowChanged(m_list->currentRow());
  updatePages();
}

void PhotoStrip::onRowChanged(int row) {
  if (row >= 0 && row < m_editors->count()) {
    m_editors->setCurrentIndex(row);
    m_panels->setCurrentIndex(row);
  }
  updatePages();
  emit currentChanged(row);
}

void PhotoStrip::updateThumbnail(PhotoEditor *editor) {
  int i = m_editors->indexOf(editor);
  if (QListWidgetItem *item = m_list->item(i))
    item->setIcon(QIcon(editor->thumbnail(kThumb)));
}

void PhotoStrip::updatePages() {
  bool any = m_editors->count() > 0;
  m_viewPages->setCurrentIndex(any ? 1 : 0);
  m_panelPages->setCurrentIndex(any ? 1 : 0);
}
