#include "photo_editor.h"
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QPixmap>
#include <QScrollArea>
#include <QTimer> // <--- IMPORTANTE
#include <QVBoxLayout>
#include <cmath>
#include <vector>

PhotoEditor::PhotoEditor(cv::Mat originalImage, QString infoText,
                         QString fileName, QWidget *parent)
    : QWidget(parent), m_fileName(fileName), m_infoText(infoText) {

  // Inicialización a Null
  m_sliderBrightness = nullptr;
  m_sliderContrast = nullptr;
  m_sliderGamma = nullptr;
  m_sliderRed = nullptr;
  m_sliderBlue = nullptr;
  m_imageLabel = nullptr;
  m_valBrightness = nullptr;
  m_valContrast = nullptr;
  m_valGamma = nullptr;
  m_valRed = nullptr;
  m_valBlue = nullptr;
  m_isReady = false;

  // Clonar imagen (y asegurar 3 canales BGR para evitar problemas de memoria)
  if (originalImage.empty()) {
    m_originalMat = cv::Mat::zeros(100, 100, CV_8UC3);
  } else {
    m_originalMat = originalImage.clone();
    if (m_originalMat.channels() == 1) {
      cv::cvtColor(m_originalMat, m_originalMat, cv::COLOR_GRAY2BGR);
    }
    // El procesado (LUT de gamma, vista previa) trabaja en 8 bits.
    if (m_originalMat.depth() == CV_16U) {
      m_originalMat.convertTo(m_originalMat, CV_8U, 1.0 / 257.0);
    }
  }

  QVBoxLayout *layout = new QVBoxLayout(this);

  // 1. Visor
  QScrollArea *scroll = new QScrollArea();
  m_imageLabel = new QLabel();
  m_imageLabel->setAlignment(Qt::AlignCenter);
  scroll->setWidget(m_imageLabel);
  scroll->setWidgetResizable(true);
  scroll->setAlignment(Qt::AlignCenter);
  layout->addWidget(scroll, 1);

  // 2. Controles
  QGroupBox *controlPanel = new QGroupBox("Digital Development");
  controlPanel->setStyleSheet("QGroupBox { border: 1px solid gray; "
                              "border-radius: 5px; margin-top: 5px; }");
  controlPanel->setMaximumHeight(380);
  QVBoxLayout *panelLayout = new QVBoxLayout(controlPanel);

  // --- CREACIÓN EXPLÍCITA DE SLIDERS (Sin Lambdas para evitar errores de
  // puntero) ---

  // Brillo
  QHBoxLayout *r1 = new QHBoxLayout();
  r1->addWidget(new QLabel("Brightness:"));
  m_sliderBrightness = new QSlider(Qt::Horizontal);
  m_sliderBrightness->setRange(-100, 100);
  m_sliderBrightness->setValue(0);
  r1->addWidget(m_sliderBrightness);
  m_valBrightness = new QLabel("0");
  r1->addWidget(m_valBrightness);
  panelLayout->addLayout(r1);

  // Contraste
  QHBoxLayout *r2 = new QHBoxLayout();
  r2->addWidget(new QLabel("Contrast:"));
  m_sliderContrast = new QSlider(Qt::Horizontal);
  m_sliderContrast->setRange(1, 300);
  m_sliderContrast->setValue(100);
  r2->addWidget(m_sliderContrast);
  m_valContrast = new QLabel("100");
  r2->addWidget(m_valContrast);
  panelLayout->addLayout(r2);

  // Gamma
  QHBoxLayout *r3 = new QHBoxLayout();
  r3->addWidget(new QLabel("Gamma:"));
  m_sliderGamma = new QSlider(Qt::Horizontal);
  m_sliderGamma->setRange(1, 500);
  m_sliderGamma->setValue(100); // 1.0 = sin cambio
  r3->addWidget(m_sliderGamma);
  m_valGamma = new QLabel("1.00");
  r3->addWidget(m_valGamma);
  panelLayout->addLayout(r3);

  // Rojo
  QHBoxLayout *r4 = new QHBoxLayout();
  r4->addWidget(new QLabel("Red (Tint):"));
  m_sliderRed = new QSlider(Qt::Horizontal);
  m_sliderRed->setRange(50, 150);
  m_sliderRed->setValue(100);
  r4->addWidget(m_sliderRed);
  m_valRed = new QLabel("100");
  r4->addWidget(m_valRed);
  panelLayout->addLayout(r4);

  // Azul
  QHBoxLayout *r5 = new QHBoxLayout();
  r5->addWidget(new QLabel("Blue (Temp):"));
  m_sliderBlue = new QSlider(Qt::Horizontal);
  m_sliderBlue->setRange(50, 150);
  m_sliderBlue->setValue(100);
  r5->addWidget(m_sliderBlue);
  m_valBlue = new QLabel("100");
  r5->addWidget(m_valBlue);
  panelLayout->addLayout(r5);

  // Botones
  QHBoxLayout *tools = new QHBoxLayout();
  m_btnRotate = new QPushButton("Rotate");
  m_btnFlip = new QPushButton("Mirror");
  tools->addWidget(m_btnRotate);
  tools->addWidget(m_btnFlip);
  panelLayout->addLayout(tools);

  m_btnSave = new QPushButton("Save: " + m_fileName);
  m_btnSave->setStyleSheet(
      "background-color: #FF9800; color: white; padding: 5px;");
  panelLayout->addWidget(m_btnSave);

  layout->addWidget(controlPanel);

  // 3. CONEXIONES
  connect(m_sliderBrightness, &QSlider::valueChanged, this,
          &PhotoEditor::updateImage);
  connect(m_sliderContrast, &QSlider::valueChanged, this,
          &PhotoEditor::updateImage);
  connect(m_sliderGamma, &QSlider::valueChanged, this,
          &PhotoEditor::updateImage);
  connect(m_sliderRed, &QSlider::valueChanged, this, &PhotoEditor::updateImage);
  connect(m_sliderBlue, &QSlider::valueChanged, this,
          &PhotoEditor::updateImage);
  connect(m_btnRotate, &QPushButton::clicked, this, &PhotoEditor::rotateRight);
  connect(m_btnFlip, &QPushButton::clicked, this, &PhotoEditor::flipMirror);
  connect(m_btnSave, &QPushButton::clicked, this, &PhotoEditor::saveRequested);

  // 4. INICIALIZACIÓN DIFERIDA (El Truco Mágico)
  m_isReady = true;
  // No llamamos a updateImage() directamente. Lo programamos para "dentro de un
  // rato" (0ms = próximo ciclo)
  QTimer::singleShot(0, this, SLOT(updateImage()));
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

void PhotoEditor::rotateRight() {
  if (m_originalMat.empty())
    return;
  cv::Mat tmp;
  cv::rotate(m_originalMat, tmp, cv::ROTATE_90_CLOCKWISE);
  m_originalMat = tmp;
  if (!m_rawMat.empty())
    cv::rotate(m_rawMat, m_rawMat, cv::ROTATE_90_CLOCKWISE);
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
  updateImage();
}

cv::Mat PhotoEditor::getProcessedImage() {
  if (m_originalMat.empty() || !m_isReady)
    return cv::Mat();
  if (!m_sliderBrightness || !m_sliderBlue)
    return m_originalMat; // Chequeo rápido

  int bri = m_sliderBrightness->value();
  double con = m_sliderContrast->value() / 100.0;
  double gam = m_sliderGamma->value() / 100.0;
  double r_f = m_sliderRed->value() / 100.0;
  double b_f = m_sliderBlue->value() / 100.0;

  cv::Mat proc = m_originalMat.clone();

  // Balance Color
  std::vector<cv::Mat> ch;
  cv::split(proc, ch);
  if (ch.size() == 3) {
    if (abs(b_f - 1.0) > 0.01)
      ch[0].convertTo(ch[0], -1, b_f, 0);
    if (abs(r_f - 1.0) > 0.01)
      ch[2].convertTo(ch[2], -1, r_f, 0);
    cv::merge(ch, proc);
  }

  // Gamma
  if (abs(gam - 1.0) > 0.01) {
    cv::Mat lut(1, 256, CV_8U);
    uchar *p = lut.ptr();
    for (int i = 0; i < 256; ++i)
      p[i] = cv::saturate_cast<uchar>(pow(i / 255.0, gam) * 255.0);
    cv::LUT(proc, lut, proc);
  }

  // Brillo/Contraste
  proc.convertTo(proc, -1, con, bri);
  return proc;
}

void PhotoEditor::updateImage() {
  if (!m_isReady || !m_imageLabel)
    return;

  // Actualizar etiquetas
  if (m_valBrightness)
    m_valBrightness->setText(QString::number(m_sliderBrightness->value()));
  if (m_valContrast)
    m_valContrast->setText(
        QString::number(m_sliderContrast->value() / 100.0, 'f', 2));
  if (m_valGamma)
    m_valGamma->setText(
        QString::number(m_sliderGamma->value() / 100.0, 'f', 2));
  if (m_valRed)
    m_valRed->setText(QString::number(m_sliderRed->value() / 100.0, 'f', 2));
  if (m_valBlue)
    m_valBlue->setText(QString::number(m_sliderBlue->value() / 100.0, 'f', 2));

  cv::Mat proc = getProcessedImage();
  if (proc.empty())
    return;

  // Asegurar formato Visual
  cv::cvtColor(proc, proc, cv::COLOR_BGR2RGB);
  if (proc.depth() == CV_16U)
    proc.convertTo(proc, CV_8U, 1.0 / 256.0);

  // Copia segura a QImage
  QImage qimg(proc.cols, proc.rows, QImage::Format_RGB888);
  for (int y = 0; y < proc.rows; ++y) {
    std::memcpy(qimg.scanLine(y), proc.ptr(y), proc.cols * 3);
  }

  QPixmap pix = QPixmap::fromImage(qimg);
  // Escalar si es muy grande
  if (pix.width() > 800 || pix.height() > 600) {
    pix = pix.scaled(800, 600, Qt::KeepAspectRatio, Qt::SmoothTransformation);
  }
  m_imageLabel->setPixmap(pix);
}
