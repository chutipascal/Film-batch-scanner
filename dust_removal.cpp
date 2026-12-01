#include "dust_removal.h"
#include <algorithm>
#include <cmath>
#include <opencv2/imgproc.hpp>
#include <vector>

namespace {
const double kDustSizeMm = 0.25;  // tamaño típico de una mota
const float kDustMargin = 0.015f; // cuánto debe pasar del percentil extremo

// Percentil p (0..100) de una imagen CV_32FC1
float percentile(const cv::Mat &m, double p) {
  cv::Mat c = m.isContinuous() ? m : m.clone();
  std::vector<float> v((const float *)c.datastart, (const float *)c.dataend);
  if (v.empty())
    return 0.f;
  size_t k = (size_t)std::lround(p / 100.0 * (v.size() - 1));
  std::nth_element(v.begin(), v.begin() + k, v.end());
  return v[k];
}

// Percentil p de los píxeles de m (CV_32FC1) donde mask (CV_8U) es 0
float percentileOutside(const cv::Mat &m, const cv::Mat &mask, double p) {
  std::vector<float> v;
  v.reserve(m.total());
  for (int y = 0; y < m.rows; ++y) {
    const float *a = m.ptr<float>(y);
    const uchar *b = mask.ptr<uchar>(y);
    for (int x = 0; x < m.cols; ++x)
      if (!b[x])
        v.push_back(a[x]);
  }
  if (v.empty())
    return percentile(m, p);
  size_t k = (size_t)std::lround(p / 100.0 * (v.size() - 1));
  std::nth_element(v.begin(), v.begin() + k, v.end());
  return v[k];
}

// Zona a ignorar: restos de portanegativos (o de marco de diapositiva) que
// tocan el borde del recorte, más una franja de r píxeles en todo el borde,
// todo ensanchado 2r. También son más claros (negativos) / oscuros
// (diapositivas) que la imagen, y si no se quitan suben el umbral o se
// toman por polvo. (Como film-frames.py de sane-epv600.)
cv::Mat edgeMask(const cv::Mat &Y, bool bright, int r) {
  cv::Mat holderish = bright ? (Y > 0.92f) : (Y < 0.06f);
  cv::Mat lab;
  int n = cv::connectedComponents(holderish, lab, 4, CV_32S);
  std::vector<uchar> touches(n, 0);
  for (int x = 0; x < lab.cols; ++x) {
    touches[lab.at<int>(0, x)] = 255;
    touches[lab.at<int>(lab.rows - 1, x)] = 255;
  }
  for (int y = 0; y < lab.rows; ++y) {
    touches[lab.at<int>(y, 0)] = 255;
    touches[lab.at<int>(y, lab.cols - 1)] = 255;
  }
  touches[0] = 0; // el fondo (no portanegativos) no cuenta
  cv::Mat edge(Y.size(), CV_8U);
  for (int y = 0; y < lab.rows; ++y) {
    const int *l = lab.ptr<int>(y);
    uchar *e = edge.ptr<uchar>(y);
    for (int x = 0; x < lab.cols; ++x)
      e[x] = touches[l[x]];
  }
  int ry = std::min(r, Y.rows), rx = std::min(r, Y.cols);
  edge.rowRange(0, ry).setTo(255);
  edge.rowRange(Y.rows - ry, Y.rows).setTo(255);
  edge.colRange(0, rx).setTo(255);
  edge.colRange(Y.cols - rx, Y.cols).setTo(255);
  cv::dilate(edge, edge,
             cv::getStructuringElement(cv::MORPH_CROSS, cv::Size(3, 3)),
             cv::Point(-1, -1), 2 * r);
  return edge;
}
} // namespace

cv::Mat removeDust(const cv::Mat &frame, double dpi, bool bright,
                   int *specks) {
  if (specks)
    *specks = 0;
  CV_Assert(frame.type() == CV_32FC3);

  const int r = std::max(1, (int)std::lround(kDustSizeMm / 25.4 * dpi));
  cv::Mat Y;
  cv::transform(frame, Y, cv::Matx13f(1 / 3.f, 1 / 3.f, 1 / 3.f));

  // Semillas: píxeles más allá del percentil extremo del fotograma.
  // th: contraste local (top-hat) del tamaño de una mota.
  cv::Mat k = cv::getStructuringElement(cv::MORPH_RECT,
                                        cv::Size(2 * r + 1, 2 * r + 1));
  // El percentil y las semillas, sin los restos de portanegativos del borde
  cv::Mat edge = edgeMask(Y, bright, r);
  cv::Mat seeds, th;
  if (bright) {
    seeds = (Y > percentileOutside(Y, edge, 99.9) + kDustMargin) & ~edge;
    cv::morphologyEx(Y, th, cv::MORPH_TOPHAT, k);
  } else {
    seeds = (Y < percentileOutside(Y, edge, 0.1) - kDustMargin) & ~edge;
    cv::morphologyEx(Y, th, cv::MORPH_BLACKHAT, k);
  }
  if (!cv::countNonZero(seeds))
    return frame.clone();

  // Las semillas más grandes que una mota son zonas claras/oscuras reales
  cv::Mat lab, stats, cent;
  int n = cv::connectedComponentsWithStats(seeds, lab, stats, cent, 4, CV_32S);
  const double maxArea = CV_PI * r * r;
  std::vector<uchar> keep(n, 0);
  for (int i = 1; i < n; ++i)
    keep[i] = stats.at<int>(i, cv::CC_STAT_AREA) <= maxArea ? 255 : 0;
  for (int y = 0; y < lab.rows; ++y) {
    const int *l = lab.ptr<int>(y);
    uchar *s = seeds.ptr<uchar>(y);
    for (int x = 0; x < lab.cols; ++x)
      s[x] = keep[l[x]];
  }
  if (!cv::countNonZero(seeds))
    return frame.clone();

  // Hacer crecer cada mota desde su semilla por píxeles de contraste local
  // alto, pero poco: una mota sobre una línea blanca no debe extenderse por
  // la línea.
  float med = percentile(th, 50);
  cv::Mat dev = cv::abs(th - med);
  float sigma = 1.4826f * percentile(dev, 50) + 1e-6f;
  cv::Mat cand = (th > std::max(0.01f, med + 3 * sigma)) | seeds;
  cv::Mat cross = cv::getStructuringElement(cv::MORPH_CROSS, cv::Size(3, 3));
  cv::Mat mask = seeds.clone();
  for (int i = 0, it = std::max(2, r / 3); i < it; ++i) {
    cv::dilate(mask, mask, cross);
    mask &= cand;
  }
  cv::dilate(mask, mask, cross, cv::Point(-1, -1), std::max(1, r / 8));

  // Rellenar cada mota por difusión desde los píxeles que la rodean (cada
  // píxel del hueco pasa a ser la media de sus 4 vecinos, iterado), en una
  // ventana pequeña por mota para que sea rápido a alta resolución.
  cv::Mat out = frame.clone();
  n = cv::connectedComponentsWithStats(mask, lab, stats, cent, 4, CV_32S);
  cv::Mat avgK = (cv::Mat_<float>(3, 3) << 0, .25f, 0, .25f, 0, .25f, 0, .25f,
                  0);
  int done = 0;
  for (int i = 1; i < n; ++i) {
    int x = stats.at<int>(i, cv::CC_STAT_LEFT);
    int y = stats.at<int>(i, cv::CC_STAT_TOP);
    int x0 = std::max(x - 2, 0), y0 = std::max(y - 2, 0);
    int x1 = std::min(x + stats.at<int>(i, cv::CC_STAT_WIDTH) + 2, out.cols);
    int y1 = std::min(y + stats.at<int>(i, cv::CC_STAT_HEIGHT) + 2, out.rows);
    cv::Rect roi(x0, y0, x1 - x0, y1 - y0);

    cv::Mat hole = (lab(roi) == i);
    cv::Mat ring;
    cv::dilate(hole, ring, cross);
    ring &= ~hole;
    if (!cv::countNonZero(ring))
      continue;

    cv::Mat win = out(roi).clone();
    win.setTo(cv::mean(win, ring), hole); // empezar por la media del borde
    int span = std::max(roi.width, roi.height);
    int iters = std::min(span * span / 2 + 10, 3000);
    cv::Mat avg;
    for (int j = 0; j < iters; ++j) {
      cv::filter2D(win, avg, -1, avgK, cv::Point(-1, -1), 0,
                   cv::BORDER_REPLICATE);
      avg.copyTo(win, hole);
    }
    win.copyTo(out(roi), hole);
    ++done;
  }
  if (specks)
    *specks = done;
  return out;
}
