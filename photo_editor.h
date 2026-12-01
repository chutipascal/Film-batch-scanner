#ifndef PHOTO_EDITOR_H
#define PHOTO_EDITOR_H

#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QWidget>
#include <opencv2/opencv.hpp>

class PhotoEditor : public QWidget {
  Q_OBJECT

public:
  explicit PhotoEditor(cv::Mat originalImage, QString infoText,
                       QString fileName, QWidget *parent = nullptr);

  cv::Mat getProcessedImage();
  QString getFileName() const { return m_fileName; }
  QString infoText() const { return m_infoText; }
  cv::Size imageSize() const { return m_originalMat.size(); }

  // Fotograma tal cual del escáner (sin niveles, polvo ni ajustes), con la
  // profundidad del escaneo (8 o 16 bits). Rotar y espejo también se le
  // aplican, para que salga orientado igual que la foto.
  void setRawImage(const cv::Mat &raw) { m_rawMat = raw; }
  const cv::Mat &rawImage() const { return m_rawMat; }

  // Ajustes actuales en las unidades que muestra la interfaz:
  // brightness -100..100, contrast 0.01..3, gamma 0.01..5, red/blue 0.5..1.5
  struct Adjustments {
    int brightness;
    double contrast, gamma, red, blue;
  };
  Adjustments adjustments() const;
  // Mueve los sliders (la vista se actualiza igual que a mano). Los valores
  // fuera de rango se recortan al rango del slider.
  void setAdjustments(const Adjustments &a);
  static Adjustments defaultAdjustments();

signals:
  void saveRequested();

public slots:
  void rotateRight();
  void flipMirror();

private slots:
  void updateImage();

private:
  cv::Mat m_originalMat;
  cv::Mat m_rawMat;
  QString m_fileName;
  QString m_infoText;
  bool m_isReady;

  QLabel *m_imageLabel;

  // Sliders de Exposición
  QSlider *m_sliderBrightness;
  QSlider *m_sliderContrast;
  QSlider *m_sliderGamma;

  // ---> NUEVOS SLIDERS DE COLOR <---
  QSlider *m_sliderRed;
  QSlider *m_sliderBlue;

  // Etiquetas numéricas
  QLabel *m_valBrightness;
  QLabel *m_valContrast;
  QLabel *m_valGamma;
  QLabel *m_valRed;  // Nuevo
  QLabel *m_valBlue; // Nuevo

  QPushButton *m_btnRotate;
  QPushButton *m_btnFlip;
  QPushButton *m_btnSave;
};

#endif
