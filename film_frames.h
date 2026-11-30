#ifndef FILM_FRAMES_H
#define FILM_FRAMES_H

// Detección de fotogramas y niveles automáticos.
// Adaptación de detect() y auto_levels() de scripts/film-frames.py
// (sane-epv600).

#include <opencv2/core.hpp>
#include <vector>

struct DetectedFrame {
  int strip;     // columna (tira o columna de diapositivas), desde 0
  cv::Rect rect; // en píxeles de la imagen escaneada
};

// Busca los fotogramas de un escaneo de la unidad de transparencias.
// holderWhite: el portanegativos sale blanco (negativos ya invertidos) o
// negro (diapositivas / positivos). minFrameMm: largo mínimo de un
// fotograma a lo largo de la tira. Devuelve los fotogramas ordenados por
// columna y, dentro de cada una, de arriba abajo. Vacío si no encuentra nada.
std::vector<DetectedFrame> detectFrames(const cv::Mat &img, double dpi,
                                        bool holderWhite,
                                        double minFrameMm = 20.0);

// Estira los niveles de un fotograma (CV_32F, 1 o 3 canales, 0..1) entre
// los percentiles clipPct y 100-clipPct, ignorando un margen del borde.
// perChannel: cada canal por separado (quita la dominante de color de un
// negativo) o los mismos límites para todos (conserva el color de una
// diapositiva). Devuelve CV_32F recortado a 0..1.
cv::Mat autoLevels(const cv::Mat &frame, bool perChannel, double clipPct = 0.3,
                   double margin = 0.03);

#endif
