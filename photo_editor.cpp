#include "photo_editor.h"
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QPixmap>
#include <QScrollArea>
#include <QVBoxLayout>
#include <cmath>

PhotoEditor::PhotoEditor(cv::Mat originalImage, QString infoText,
                         QString fileName, QWidget *parent)
    : QWidget(parent), m_fileName(fileName) {

  // --- SEGURIDAD: Inicializar todo a nullptr ---
  m_sliderBrightness = nullptr;
  m_sliderContrast = nullptr;
  m_sliderGamma = nullptr;
  m_imageLabel = nullptr;
  m_valBrightness = nullptr;
  m_valContrast = nullptr;
  m_valGamma = nullptr;
  m_isReady = false; // <--- BANDERA DE SEGURIDAD IMPORTANTE

  m_originalMat = originalImage.clone();

  QVBoxLayout *layout = new QVBoxLayout(this);

  // 1. Visualización
  QScrollArea *scroll = new QScrollArea();
  m_imageLabel = new QLabel();
  m_imageLabel->setAlignment(Qt::AlignCenter);
  scroll->setWidget(m_imageLabel);
  scroll->setWidgetResizable(true);
  scroll->setAlignment(Qt::AlignCenter);
  layout->addWidget(scroll, 1);

  // 2. Panel de Controles
  QGroupBox *controlPanel = new QGroupBox("Ajustes de Revelado");
  controlPanel->setStyleSheet(
      "QGroupBox { font-weight: bold; border: 1px solid #999; border-radius: "
      "5px; margin-top: 10px; background-color: #f0f0f0; }");
  controlPanel->setMaximumHeight(300);

  QVBoxLayout *panelLayout = new QVBoxLayout(controlPanel);

  auto createSliderRow = [&](QString name, QSlider *&slider, QLabel *&valLabel,
                             int min, int max, int def) {
    QHBoxLayout *row = new QHBoxLayout();
    QLabel *lblName = new QLabel(name);
    lblName->setFixedWidth(120);
    lblName->setStyleSheet("color: black; font-weight: bold;");

    slider = new QSlider(Qt::Horizontal);
    slider->setRange(min, max);
    slider->setValue(def);

    valLabel = new QLabel(QString::number(def));
    valLabel->setFixedWidth(40);
    valLabel->setStyleSheet("color: blue; font-weight: bold;");
    valLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    row->addWidget(lblName);
    row->addWidget(slider);
    row->addWidget(valLabel);
    panelLayout->addLayout(row);

    connect(slider, &QSlider::valueChanged, this, &PhotoEditor::updateImage);
  };

  createSliderRow("Brillo:", m_sliderBrightness, m_valBrightness, -100, 100, 0);
  createSliderRow("Contraste:", m_sliderContrast, m_valContrast, 1, 300, 100);
  createSliderRow("Gamma:", m_sliderGamma, m_valGamma, 1, 500, 220);

  // Herramientas
  QHBoxLayout *toolsLayout = new QHBoxLayout();

  m_btnRotate = new QPushButton("↻ Rotar 90°");
  m_btnRotate->setStyleSheet("background-color: #607D8B; color: white; "
                             "padding: 5px; font-weight: bold;");
  connect(m_btnRotate, &QPushButton::clicked, this, &PhotoEditor::rotateRight);

  m_btnFlip = new QPushButton("↔ Espejo");
  m_btnFlip->setStyleSheet("background-color: #607D8B; color: white; padding: "
                           "5px; font-weight: bold;");
  connect(m_btnFlip, &QPushButton::clicked, this, &PhotoEditor::flipMirror);

  toolsLayout->addWidget(m_btnRotate);
  toolsLayout->addWidget(m_btnFlip);
  panelLayout->addLayout(toolsLayout);

  // Botón Guardar
  m_btnSave = new QPushButton("💾 Guardar como " + m_fileName);
  m_btnSave->setStyleSheet(
      "background-color: #FF9800; color: white; font-weight: bold; padding: "
      "8px; margin-top: 5px; border-radius: 4px;");
  connect(m_btnSave, &QPushButton::clicked, this, &PhotoEditor::saveRequested);
  panelLayout->addWidget(m_btnSave);

  QLabel *infoLabel = new QLabel(infoText);
  infoLabel->setTextFormat(Qt::RichText);
  infoLabel->setAlignment(Qt::AlignCenter);
  infoLabel->setStyleSheet("background-color: #ffffff; color: #000000; "
                           "font-size: 14px; font-weight: bold; padding: 5px; "
                           "border: 1px solid #ccc; border-radius: 4px;");
  panelLayout->addWidget(infoLabel);

  layout->addWidget(controlPanel);

  // --- ACTIVAR BANDERA ---
  m_isReady = true;
  // Ahora sí podemos actualizar la imagen sin riesgo
  updateImage();
}

void PhotoEditor::rotateRight() {
  if (m_originalMat.empty())
    return;
  cv::Mat tmp;
  cv::rotate(m_originalMat, tmp, cv::ROTATE_90_CLOCKWISE);
  m_originalMat = tmp;
  updateImage();
}

void PhotoEditor::flipMirror() {
  if (m_originalMat.empty())
    return;
  cv::Mat tmp;
  cv::flip(m_originalMat, tmp, 1);
  m_originalMat = tmp;
  updateImage();
}

cv::Mat PhotoEditor::getProcessedImage() {
  if (m_originalMat.empty())
    return cv::Mat();
  // Si los controles no están listos, devolver original
  if (!m_isReady || !m_sliderBrightness)
    return m_originalMat;

  int brightness = m_sliderBrightness->value();
  double contrast = m_sliderContrast->value() / 100.0;
  double gamma = m_sliderGamma->value() / 100.0;

  cv::Mat processed = m_originalMat.clone();

  if (std::abs(gamma - 1.0) > 0.01) {
    cv::Mat lookUpTable(1, 256, CV_8U);
    uchar *p = lookUpTable.ptr();
    for (int i = 0; i < 256; ++i)
      p[i] = cv::saturate_cast<uchar>(pow(i / 255.0, gamma) * 255.0);
    cv::LUT(processed, lookUpTable, processed);
  }

  processed.convertTo(processed, -1, contrast, brightness);
  return processed;
}

void PhotoEditor::updateImage() {
  // Si no estamos listos o no hay etiqueta, no hacer nada (evita CRASH)
  if (!m_isReady || !m_imageLabel)
    return;

  // Actualizar etiquetas texto
  if (m_valBrightness)
    m_valBrightness->setText(QString::number(m_sliderBrightness->value()));
  if (m_valContrast)
    m_valContrast->setText(
        QString::number(m_sliderContrast->value() / 100.0, 'f', 2));
  if (m_valGamma)
    m_valGamma->setText(
        QString::number(m_sliderGamma->value() / 100.0, 'f', 2));

  cv::Mat processed = getProcessedImage();
  if (processed.empty())
    return;

  cv::cvtColor(processed, processed, cv::COLOR_BGR2RGB);
  if (processed.depth() == CV_16U)
    processed.convertTo(processed, CV_8U, 1.0 / 256.0);

  // Copia de memoria segura (Línea por línea para evitar problemas de
  // alineación)
  QImage qimg(processed.cols, processed.rows, QImage::Format_RGB888);
  for (int y = 0; y < processed.rows; ++y) {
    const uchar *srcLine = processed.ptr(y);
    uchar *dstLine = qimg.scanLine(y);
    std::memcpy(dstLine, srcLine, processed.cols * 3);
  }

  QPixmap pixmap = QPixmap::fromImage(qimg);
  QPixmap scaled;
  if (pixmap.height() > pixmap.width()) {
    scaled = pixmap.scaledToHeight(600, Qt::SmoothTransformation);
  } else {
    scaled = pixmap.scaledToWidth(800, Qt::SmoothTransformation);
  }
  m_imageLabel->setPixmap(scaled);
}
