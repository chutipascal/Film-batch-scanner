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

signals:
  void saveRequested();

private slots:
  void updateImage();
  void rotateRight();
  void flipMirror();

private:
  cv::Mat m_originalMat;
  QString m_fileName;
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
