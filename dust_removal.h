#ifndef DUST_REMOVAL_H
#define DUST_REMOVAL_H

#include <opencv2/core.hpp>

// Resolución mínima a la que se ofrece la eliminación de polvo: por debajo
// las motas ocupan muy pocos píxeles para distinguirlas del detalle real.
const int kMinDustDpi = 800;

// Elimina motas de polvo de un fotograma (CV_32FC3, valores 0..1) antes de
// los niveles. Adaptación de remove_dust() de scripts/film-frames.py
// (sane-epv600): el polvo es opaco, así que en un negativo invertido es más
// claro que cualquier cosa que pueda dar la película (bright = true). Los
// restos de portanegativos que tocan el borde del recorte se ignoran. Solo
// sirve para negativos: en una diapositiva el polvo no es más oscuro que las
// sombras más profundas (la app no lo ofrece con diapositivas). Devuelve la
// imagen limpia y, si se pide, el número de motas retocadas.
cv::Mat removeDust(const cv::Mat &frame, double dpi, bool bright,
                   int *specks = nullptr);

#endif
