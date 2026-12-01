#ifndef PHOTO_EDITOR_H
#define PHOTO_EDITOR_H

#include <QImage>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QSlider>
#include <QWidget>
#include <opencv2/opencv.hpp>

class HistogramWidget;

// Una foto escaneada. El propio widget es la vista grande (va en el centro
// de la ventana y se adapta a su tamaño); sus controles de revelado son otro
// widget, controlsPanel(), que la ventana pone en el panel derecho.
class PhotoEditor : public QWidget {
  Q_OBJECT

public:
  explicit PhotoEditor(cv::Mat originalImage, QString infoText,
                       QString fileName, QWidget *parent = nullptr);
  ~PhotoEditor() override;

  // La foto a resolución completa con los ajustes aplicados (para guardar)
  cv::Mat getProcessedImage();
  QString getFileName() const { return m_fileName; }
  QString infoText() const { return m_infoText; }
  cv::Size imageSize() const { return m_originalMat.size(); }

  // Fotograma tal cual del escáner (sin niveles, polvo ni ajustes), con la
  // profundidad del escaneo (8 o 16 bits). Rotar y espejo también se le
  // aplican, para que salga orientado igual que la foto.
  void setRawImage(const cv::Mat &raw) { m_rawMat = raw; }
  const cv::Mat &rawImage() const { return m_rawMat; }

  // Panel de revelado de esta foto (lo coloca la ventana)
  QWidget *controlsPanel() const { return m_controls; }
  // Miniatura de la vista previa actual, para la tira de fotos
  QPixmap thumbnail(const QSize &size) const;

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
  // La vista previa ha cambiado (ajustes, giro): para la miniatura
  void previewChanged();

public slots:
  void rotateRight();
  void flipMirror();
  void resetAdjustments();

private slots:
  void updateImage();

protected:
  void resizeEvent(QResizeEvent *event) override;

private:
  cv::Mat processImage(const cv::Mat &src) const;
  void rebuildPreviewSource();
  void showScaled();

  cv::Mat m_originalMat; // 8 bits, resolución completa
  cv::Mat m_previewSrc;  // copia reducida para la vista previa (rápida)
  cv::Mat m_rawMat;
  QImage m_preview;      // vista previa procesada
  QString m_fileName;
  QString m_infoText;
  bool m_isReady = false;

  QLabel *m_imageLabel = nullptr;
  QPointer<QWidget> m_controls;
  HistogramWidget *m_histogram = nullptr;

  QSlider *m_sliderBrightness = nullptr;
  QSlider *m_sliderContrast = nullptr;
  QSlider *m_sliderGamma = nullptr;
  QSlider *m_sliderRed = nullptr;
  QSlider *m_sliderBlue = nullptr;

  QLabel *m_valBrightness = nullptr;
  QLabel *m_valContrast = nullptr;
  QLabel *m_valGamma = nullptr;
  QLabel *m_valRed = nullptr;
  QLabel *m_valBlue = nullptr;

  QPushButton *m_btnRotate = nullptr;
  QPushButton *m_btnFlip = nullptr;
  QPushButton *m_btnReset = nullptr;
  QPushButton *m_btnSave = nullptr;
};

#endif
