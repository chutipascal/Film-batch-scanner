#include "photo_editor.h"
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QResizeEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>
#include <vector>

namespace {
// Lado mayor de la copia con la que se calcula la vista previa: los
// ajustes se ven al instante aunque el escaneo sea de 6400 dpi
const int kPreviewMax = 1600;
} // namespace

// --- HISTOGRAMA RGB de la vista previa ---
class HistogramWidget : public QWidget {
public:
  explicit HistogramWidget(QWidget *parent = nullptr) : QWidget(parent) {
    setMinimumHeight(90);
    setToolTip("Histogram of the photo as shown (red, green, blue)");
  }
  void setImage(const QImage &img) {
    for (auto &h : m_hist)
      std::fill(h.begin(), h.end(), 0);
    QImage im = img.convertToFormat(QImage::Format_RGB888);
    for (int y = 0; y < im.height(); y += 2) {
      const uchar *p = im.constScanLine(y);
      for (int x = 0; x < im.width(); x += 2) {
        ++m_hist[0][p[3 * x]];
        ++m_hist[1][p[3 * x + 1]];
        ++m_hist[2][p[3 * x + 2]];
      }
    }
    update();
  }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor(0x1e, 0x1e, 0x1e));
    // Suavizado (los niveles estirados dejan huecos entre valores y el
    // histograma sale "en peine") y escala con raíz cuadrada para que los
    // picos no aplasten el resto
    std::vector<double> sm[3];
    double maxv = 1;
    for (int c = 0; c < 3; ++c) {
      sm[c].assign(256, 0.0);
      for (int i = 0; i < 256; ++i) {
        double sum = 0;
        int n = 0;
        for (int k = std::max(0, i - 3); k <= std::min(255, i + 3); ++k, ++n)
          sum += m_hist[c][k];
        sm[c][i] = std::sqrt(sum / n);
        if (i > 0 && i < 255)
          maxv = std::max(maxv, sm[c][i]);
      }
    }
    const QColor colors[3] = {QColor(230, 80, 80, 140), QColor(80, 200, 80, 140),
                              QColor(90, 140, 240, 140)};
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_Plus);
    for (int c = 0; c < 3; ++c) {
      QPainterPath path;
      path.moveTo(0, height());
      for (int i = 0; i < 256; ++i) {
        double v = std::min(1.0, sm[c][i] / maxv);
        path.lineTo(i * (width() - 1) / 255.0, height() - v * (height() - 2));
      }
      path.lineTo(width(), height());
      path.closeSubpath();
      p.fillPath(path, colors[c]);
    }
  }

private:
  std::vector<int> m_hist[3] = {std::vector<int>(256), std::vector<int>(256),
                                std::vector<int>(256)};
};

PhotoEditor::PhotoEditor(cv::Mat originalImage, QString infoText,
                         QString fileName, QWidget *parent)
    : QWidget(parent), m_fileName(fileName), m_infoText(infoText) {

  // Copia en 8 bits y 3 canales (la vista y los ajustes trabajan así)
  if (originalImage.empty()) {
    m_originalMat = cv::Mat::zeros(100, 100, CV_8UC3);
  } else {
    m_originalMat = originalImage.clone();
    if (m_originalMat.channels() == 1)
      cv::cvtColor(m_originalMat, m_originalMat, cv::COLOR_GRAY2BGR);
    if (m_originalMat.depth() == CV_16U)
      m_originalMat.convertTo(m_originalMat, CV_8U, 1.0 / 257.0);
  }
  rebuildPreviewSource();

  // --- VISTA (este widget) ---
  QVBoxLayout *layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  m_imageLabel = new QLabel();
  m_imageLabel->setObjectName("photoView");
  m_imageLabel->setAlignment(Qt::AlignCenter);
  m_imageLabel->setMinimumSize(200, 150);
  m_imageLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
  layout->addWidget(m_imageLabel);

  // --- PANEL DE REVELADO (va en el panel derecho de la ventana) ---
  m_controls = new QWidget();
  QVBoxLayout *panel = new QVBoxLayout(m_controls);
  panel->setContentsMargins(0, 0, 0, 0);

  QLabel *title = new QLabel(m_infoText.section("  |  ", 0, 0));
  title->setObjectName("photoTitle");
  panel->addWidget(title);
  QLabel *size = new QLabel(m_infoText.section("  |  ", 1));
  size->setObjectName("photoInfo");
  panel->addWidget(size);

  // Fila de un ajuste: nombre y valor arriba, slider debajo
  auto addSlider = [](QGridLayout *g, int row, const QString &name, int min,
                      int max, int value, QSlider *&slider, QLabel *&val) {
    g->addWidget(new QLabel(name), row * 2, 0);
    val = new QLabel();
    val->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    val->setObjectName("sliderValue");
    g->addWidget(val, row * 2, 1);
    slider = new QSlider(Qt::Horizontal);
    slider->setRange(min, max);
    slider->setValue(value);
    g->addWidget(slider, row * 2 + 1, 0, 1, 2);
  };

  QGroupBox *tone = new QGroupBox("Tone");
  QGridLayout *toneGrid = new QGridLayout(tone);
  addSlider(toneGrid, 0, "Brightness", -100, 100, 0, m_sliderBrightness,
            m_valBrightness);
  addSlider(toneGrid, 1, "Contrast", 1, 300, 100, m_sliderContrast,
            m_valContrast);
  addSlider(toneGrid, 2, "Gamma", 1, 500, 100, m_sliderGamma, m_valGamma);
  panel->addWidget(tone);

  QGroupBox *color = new QGroupBox("Color");
  QGridLayout *colorGrid = new QGridLayout(color);
  addSlider(colorGrid, 0, "Red (tint)", 50, 150, 100, m_sliderRed, m_valRed);
  addSlider(colorGrid, 1, "Blue (temperature)", 50, 150, 100, m_sliderBlue,
            m_valBlue);
  panel->addWidget(color);

  QHBoxLayout *tools = new QHBoxLayout();
  m_btnRotate = new QPushButton("Rotate");
  m_btnRotate->setToolTip("Rotate 90° clockwise");
  m_btnFlip = new QPushButton("Mirror");
  m_btnFlip->setToolTip("Flip horizontally");
  m_btnReset = new QPushButton("Reset");
  m_btnReset->setToolTip("Back to no adjustments");
  tools->addWidget(m_btnRotate);
  tools->addWidget(m_btnFlip);
  tools->addWidget(m_btnReset);
  panel->addLayout(tools);

  m_histogram = new HistogramWidget();
  panel->addWidget(m_histogram);
  panel->addStretch();

  m_btnSave = new QPushButton("Save this photo...");
  m_btnSave->setToolTip("Save as " + m_fileName + " (choose name and folder)");
  panel->addWidget(m_btnSave);

  // --- CONEXIONES ---
  for (QSlider *s : {m_sliderBrightness, m_sliderContrast, m_sliderGamma,
                     m_sliderRed, m_sliderBlue})
    connect(s, &QSlider::valueChanged, this, &PhotoEditor::updateImage);
  connect(m_btnRotate, &QPushButton::clicked, this, &PhotoEditor::rotateRight);
  connect(m_btnFlip, &QPushButton::clicked, this, &PhotoEditor::flipMirror);
  connect(m_btnReset, &QPushButton::clicked, this,
          &PhotoEditor::resetAdjustments);
  connect(m_btnSave, &QPushButton::clicked, this, &PhotoEditor::saveRequested);

  // Primera vista previa en el siguiente ciclo de eventos
  m_isReady = true;
  QTimer::singleShot(0, this, &PhotoEditor::updateImage);
}

PhotoEditor::~PhotoEditor() {
  // El panel vive en otro sitio de la ventana: se va con la foto
  if (m_controls)
    delete m_controls;
}

// --- AJUSTES (también los usa el control remoto / MCP) ---
// Los sliders guardan enteros: contraste, gamma, rojo y azul en centésimas.
PhotoEditor::Adjustments PhotoEditor::defaultAdjustments() {
  return {0, 1.0, 1.0, 1.0, 1.0};
}

PhotoEditor::Adjustments PhotoEditor::adjustments() const {
  return {m_sliderBrightness->value(), m_sliderContrast->value() / 100.0,
          m_sliderGamma->value() / 100.0, m_sliderRed->value() / 100.0,
          m_sliderBlue->value() / 100.0};
}

void PhotoEditor::setAdjustments(const Adjustments &a) {
  // QSlider::setValue ya recorta al rango; cada cambio repinta la vista
  m_sliderBrightness->setValue(a.brightness);
  m_sliderContrast->setValue((int)std::lround(a.contrast * 100));
  m_sliderGamma->setValue((int)std::lround(a.gamma * 100));
  m_sliderRed->setValue((int)std::lround(a.red * 100));
  m_sliderBlue->setValue((int)std::lround(a.blue * 100));
}

void PhotoEditor::resetAdjustments() { setAdjustments(defaultAdjustments()); }

void PhotoEditor::rebuildPreviewSource() {
  double scale = (double)kPreviewMax /
                 std::max(m_originalMat.cols, m_originalMat.rows);
  if (scale < 1.0)
    cv::resize(m_originalMat, m_previewSrc, cv::Size(), scale, scale,
               cv::INTER_AREA);
  else
    m_previewSrc = m_originalMat;
}

void PhotoEditor::rotateRight() {
  if (m_originalMat.empty())
    return;
  cv::Mat tmp;
  cv::rotate(m_originalMat, tmp, cv::ROTATE_90_CLOCKWISE);
  m_originalMat = tmp;
  if (!m_rawMat.empty())
    cv::rotate(m_rawMat, m_rawMat, cv::ROTATE_90_CLOCKWISE);
  rebuildPreviewSource();
  updateImage();
}

void PhotoEditor::flipMirror() {
  if (m_originalMat.empty())
    return;
  cv::Mat tmp;
  cv::flip(m_originalMat, tmp, 1);
  m_originalMat = tmp;
  if (!m_rawMat.empty())
    cv::flip(m_rawMat, m_rawMat, 1);
  rebuildPreviewSource();
  updateImage();
}

// Aplica los ajustes de los sliders a una imagen BGR de 8 bits
cv::Mat PhotoEditor::processImage(const cv::Mat &src) const {
  int bri = m_sliderBrightness->value();
  double con = m_sliderContrast->value() / 100.0;
  double gam = m_sliderGamma->value() / 100.0;
  double r_f = m_sliderRed->value() / 100.0;
  double b_f = m_sliderBlue->value() / 100.0;

  cv::Mat proc = src.clone();

  // Balance de color
  std::vector<cv::Mat> ch;
  cv::split(proc, ch);
  if (ch.size() == 3) {
    if (std::abs(b_f - 1.0) > 0.01)
      ch[0].convertTo(ch[0], -1, b_f, 0);
    if (std::abs(r_f - 1.0) > 0.01)
      ch[2].convertTo(ch[2], -1, r_f, 0);
    cv::merge(ch, proc);
  }

  // Gamma
  if (std::abs(gam - 1.0) > 0.01) {
    cv::Mat lut(1, 256, CV_8U);
    uchar *p = lut.ptr();
    for (int i = 0; i < 256; ++i)
      p[i] = cv::saturate_cast<uchar>(std::pow(i / 255.0, gam) * 255.0);
    cv::LUT(proc, lut, proc);
  }

  // Brillo / contraste
  proc.convertTo(proc, -1, con, bri);
  return proc;
}

cv::Mat PhotoEditor::getProcessedImage() {
  if (m_originalMat.empty() || !m_isReady)
    return cv::Mat();
  return processImage(m_originalMat);
}

void PhotoEditor::updateImage() {
  if (!m_isReady || !m_imageLabel)
    return;

  m_valBrightness->setText(QString::number(m_sliderBrightness->value()));
  m_valContrast->setText(
      QString::number(m_sliderContrast->value() / 100.0, 'f', 2));
  m_valGamma->setText(QString::number(m_sliderGamma->value() / 100.0, 'f', 2));
  m_valRed->setText(QString::number(m_sliderRed->value() / 100.0, 'f', 2));
  m_valBlue->setText(QString::number(m_sliderBlue->value() / 100.0, 'f', 2));

  cv::Mat proc = processImage(m_previewSrc);
  if (proc.empty())
    return;
  cv::cvtColor(proc, proc, cv::COLOR_BGR2RGB);
  m_preview = QImage(proc.data, proc.cols, proc.rows, (int)proc.step,
                     QImage::Format_RGB888)
                  .copy();
  m_histogram->setImage(m_preview);
  showScaled();
  emit previewChanged();
}

// La foto ocupa todo el espacio disponible, sin deformarla
void PhotoEditor::showScaled() {
  if (m_preview.isNull())
    return;
  QSize avail = m_imageLabel->size() - QSize(16, 16);
  if (avail.width() < 10 || avail.height() < 10)
    return;
  m_imageLabel->setPixmap(QPixmap::fromImage(m_preview.scaled(
      avail, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
}

void PhotoEditor::resizeEvent(QResizeEvent *event) {
  QWidget::resizeEvent(event);
  showScaled();
}

QPixmap PhotoEditor::thumbnail(const QSize &size) const {
  if (m_preview.isNull())
    return QPixmap();
  return QPixmap::fromImage(
      m_preview.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
}
