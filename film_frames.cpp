#include "film_frames.h"
#include <algorithm>
#include <cmath>
#include <opencv2/imgproc.hpp>

namespace {
// La detección no necesita más resolución: se hace sobre una copia reducida
// (menos memoria y mucho más rápido a 3200/6400 dpi).
const double kDetectDpi = 400.0;

// Media móvil como np.convolve(v, ones(n)/n, mode="same")
std::vector<double> smooth(const std::vector<double> &v, double nIn) {
  int n = std::max(1, (int)nIn);
  int N = (int)v.size();
  std::vector<double> pre(N + 1, 0.0);
  for (int i = 0; i < N; ++i)
    pre[i + 1] = pre[i] + v[i];
  std::vector<double> out(N);
  int off = (n - 1) / 2;
  for (int i = 0; i < N; ++i) {
    int hi = std::min(N - 1, i + off);
    int lo = std::max(0, i + off - (n - 1));
    out[i] = (hi >= lo) ? (pre[hi + 1] - pre[lo]) / n : 0.0;
  }
  return out;
}

// Tramos [inicio, fin) a true de al menos minLen elementos
std::vector<std::pair<int, int>> runs(const std::vector<bool> &m, int minLen) {
  std::vector<std::pair<int, int>> out;
  int N = (int)m.size();
  for (int i = 0; i < N;) {
    if (!m[i]) {
      ++i;
      continue;
    }
    int s = i;
    while (i < N && m[i])
      ++i;
    if (i - s >= minLen)
      out.push_back({s, i});
  }
  return out;
}

double median(std::vector<double> v) {
  if (v.empty())
    return 0.0;
  std::sort(v.begin(), v.end());
  size_t n = v.size();
  return (n % 2) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}
} // namespace

std::vector<DetectedFrame> detectFrames(const cv::Mat &img, double dpi,
                                        bool holderWhite, double minFrameMm) {
  std::vector<DetectedFrame> result;
  if (img.empty() || dpi <= 0)
    return result;

  // Luminancia 0..1 a resolución reducida
  double s = std::min(1.0, kDetectDpi / dpi);
  cv::Mat small;
  if (s < 1.0)
    cv::resize(img, small, cv::Size(), s, s, cv::INTER_AREA);
  else
    small = img;
  cv::Mat L;
  small.convertTo(L, CV_32F,
                  small.depth() == CV_16U ? 1.0 / 65535.0 : 1.0 / 255.0);
  if (L.channels() == 3)
    cv::transform(L, L, cv::Matx13f(1 / 3.f, 1 / 3.f, 1 / 3.f));
  else if (L.channels() != 1)
    return result;

  const double mm = dpi * s / 25.4;
  const int H = L.rows, W = L.cols;
  cv::Mat holder = holderWhite ? (L > 0.92f) : (L < 0.06f); // 255 / 0

  // Columnas con película: una tira / columna de diapositivas mide >= 15 mm
  std::vector<double> colFilm(W);
  for (int x = 0; x < W; ++x)
    colFilm[x] = 1.0 - (double)cv::countNonZero(holder.col(x)) / H;
  std::vector<double> colS = smooth(colFilm, 2 * mm);
  std::vector<bool> filmCols(W);
  for (int x = 0; x < W; ++x)
    filmCols[x] = colS[x] > 0.25;
  auto strips = runs(filmCols, (int)(15 * mm));

  for (int si = 0; si < (int)strips.size(); ++si) {
    int x0 = strips[si].first, x1 = strips[si].second;
    // Las filas se juzgan solo por el centro de la tira: el borde con las
    // perforaciones (luz del portanegativos) nunca es uniforme.
    int cw = x1 - x0;
    int c0 = x0 + (int)(0.3 * cw), c1 = x1 - (int)(0.3 * cw);
    int cn = std::max(1, c1 - c0);

    std::vector<double> sd(H), mean(H);
    std::vector<bool> holdRows(H), flat(H);
    for (int y = 0; y < H; ++y) {
      const float *l = L.ptr<float>(y);
      const uchar *h = holder.ptr<uchar>(y);
      double sum = 0, sum2 = 0;
      int hc = 0;
      for (int x = c0; x < c1; ++x) {
        sum += l[x];
        sum2 += (double)l[x] * l[x];
        hc += h[x] != 0;
      }
      mean[y] = sum / cn;
      sd[y] = std::sqrt(std::max(0.0, sum2 / cn - mean[y] * mean[y]));
      holdRows[y] = (double)hc / cn > 0.5;
      flat[y] = sd[y] < 0.02;
    }

    // Base de la película (sin exponer, entre fotogramas): el nivel más
    // frecuente entre las filas uniformes que no son portanegativos.
    // Solo en negativos: en diapositivas los huecos son el marco (opaco, ya
    // cuenta como portanegativos) y la película sin exponer es negra, así que
    // no hay base; buscarla confundiría con base una franja uniforme de la
    // imagen (un cielo) y la recortaría. (Diferencia con film-frames.py.)
    bool hasBase = false;
    double base = 0;
    if (holderWhite) {
      // La película sin exponer es lo más oscuro de un negativo invertido y
      // aparece entre cada par de fotogramas: tomar el nivel uniforme más
      // oscuro que se repite en al menos dos tramos (de >= 0,5 mm) distintos.
      // Así no deciden las zonas uniformes de la imagen (cielos, paredes),
      // que son más claras aunque ocupen más filas, ni una franja negra
      // suelta del portanegativos. (Diferencia con film-frames.py.)
      std::vector<bool> baseRow(H);
      for (int y = 0; y < H; ++y)
        baseRow[y] = flat[y] && !holdRows[y];
      std::vector<double> levels;
      for (auto &r : runs(baseRow, std::max(1, (int)(0.5 * mm)))) {
        std::vector<double> m(mean.begin() + r.first, mean.begin() + r.second);
        levels.push_back(median(m));
      }
      std::sort(levels.begin(), levels.end());
      for (size_t i = 0; i < levels.size() && !hasBase; ++i) {
        std::vector<double> close;
        for (double l : levels)
          if (std::fabs(l - levels[i]) <= 0.02)
            close.push_back(l);
        if (close.size() >= 2) {
          base = median(close);
          hasBase = true;
        }
      }
    }
    // Si no se ha encontrado: el nivel más frecuente entre las filas
    // uniformes (el método original)
    if (holderWhite && !hasBase) {
      std::vector<int> hist(100, 0);
      int count = 0;
      for (int y = 0; y < H; ++y)
        if (flat[y] && !holdRows[y]) {
          int b = std::min(99, std::max(0, (int)(mean[y] * 100)));
          ++hist[b];
          ++count;
        }
      if (count > 0.5 * mm) {
        int arg = (int)(std::max_element(hist.begin(), hist.end()) -
                        hist.begin());
        base = arg / 100.0 + 0.005;
        hasBase = true;
      }
    }

    std::vector<double> gapF(H);
    for (int y = 0; y < H; ++y) {
      bool g = holdRows[y];
      if (hasBase)
        // 0,03: las separaciones reales están a < 0,01 de la base; con 0,04
        // las zonas uniformes de imagen de un escaneo de poco contraste
        // pasaban por separación y partían el fotograma
        g = g || (flat[y] && std::fabs(mean[y] - base) < 0.03);
      gapF[y] = g ? 1.0 : 0.0;
    }
    std::vector<double> gapS = smooth(gapF, 0.3 * mm);
    std::vector<bool> notGap(H);
    for (int y = 0; y < H; ++y)
      notGap[y] = !(gapS[y] > 0.5);
    auto rows = runs(notGap, (int)(minFrameMm * mm));
    // Fotogramas cuyo tamaño se ha supuesto (recuperados o ensanchados)
    std::vector<bool> guessed(rows.size(), false);

    // Los fotogramas muy oscuros parecen base y se pierden. Conocidos el
    // largo y la separación de esta tira, buscar uno más antes del primero
    // y después del último que tenga contenido y siga sobre película.
    if (rows.size() >= 2) {
      std::vector<double> lens, gaps;
      for (size_t i = 0; i < rows.size(); ++i) {
        lens.push_back(rows[i].second - rows[i].first);
        if (i + 1 < rows.size())
          gaps.push_back(rows[i + 1].first - rows[i].second);
      }
      int flen = (int)median(lens), fgap = (int)median(gaps);
      auto hasFrame = [&](int y0, int y1) {
        if (y0 < 0 || y1 > H || y1 <= y0)
          return false;
        int onFilm = 0, detail = 0;
        for (int y = y0; y < y1; ++y) {
          onFilm += !holdRows[y];
          detail += sd[y] > 0.02;
        }
        double n = y1 - y0;
        return onFilm / n > 0.9 && detail / n > 0.15;
      };
      while (hasFrame(rows.back().second + fgap,
                      rows.back().second + fgap + flen)) {
        int y0 = rows.back().second + fgap;
        rows.push_back({y0, y0 + flen});
        guessed.push_back(true);
      }
      while (hasFrame(rows.front().first - fgap - flen,
                      rows.front().first - fgap)) {
        int y1 = rows.front().first - fgap;
        rows.insert(rows.begin(), {y1 - flen, y1});
        guessed.insert(guessed.begin(), true);
      }
    }

    // Recortar las columnas que casi no son imagen (borde, marco)
    struct F {
      int y0, y1, x0, x1;
      bool guessed;
    };
    std::vector<F> sf;
    for (size_t ri = 0; ri < rows.size(); ++ri) {
      int y0 = rows[ri].first, y1 = rows[ri].second;
      std::vector<double> nonimg(cw, 0.0);
      for (int y = y0; y < y1; ++y) {
        const float *l = L.ptr<float>(y);
        const uchar *h = holder.ptr<uchar>(y);
        for (int x = x0; x < x1; ++x) {
          bool ni = h[x] != 0 || (hasBase && std::fabs(l[x] - base) < 0.03);
          nonimg[x - x0] += ni;
        }
      }
      for (double &v : nonimg)
        v /= (y1 - y0);
      std::vector<double> ns = smooth(nonimg, 0.5 * mm);
      std::vector<bool> keep(cw);
      for (int i = 0; i < cw; ++i)
        keep[i] = ns[i] < 0.6;
      auto cr = runs(keep, (int)(2 * mm));
      int cx0 = 0, cx1 = 0;
      for (auto &c : cr)
        if (c.second - c.first > cx1 - cx0) {
          cx0 = c.first;
          cx1 = c.second;
        }
      sf.push_back({y0, y1, x0 + cx0, x0 + cx1, guessed[ri]});
    }

    // Los fotogramas oscuros también se recortan de más a los lados: usar
    // el ancho típico de la tira para los mucho más estrechos
    if (!sf.empty()) {
      std::vector<double> widths;
      for (auto &f : sf)
        widths.push_back(f.x1 - f.x0);
      // Ancho típico sin contar los fotogramas que se han quedado casi sin
      // ancho (si no, unos pocos ceros hunden la mediana y un fotograma
      // demasiado estrecho deja de parecerlo)
      double wmax = *std::max_element(widths.begin(), widths.end());
      std::vector<double> wideEnough;
      for (double w : widths)
        if (w >= 0.5 * wmax)
          wideEnough.push_back(w);
      double wmed = median(wideEnough);
      std::vector<double> gx0v, gx1v;
      for (auto &f : sf)
        if (f.x1 - f.x0 >= 0.8 * wmed) {
          gx0v.push_back(f.x0);
          gx1v.push_back(f.x1);
        }
      int gx0 = (int)median(gx0v), gx1 = (int)median(gx1v);
      for (auto &f : sf)
        if (f.x1 - f.x0 < 0.8 * wmed) {
          f.x0 = gx0;
          f.x1 = gx1;
          f.guessed = true;
        }
    }

    // Los fotogramas de tamaño supuesto pueden salirse de la película (p. ej.
    // el último de la tira, si la película acaba antes): quitar las filas y
    // columnas del borde que son casi todo portanegativos, como mucho un 15%
    // por lado para no comerse una zona clara de la imagen (un cielo).
    // (Diferencia con film-frames.py.)
    auto rowHolder = [&](int y, int a, int b) {
      return (double)cv::countNonZero(holder.row(y).colRange(a, b)) / (b - a);
    };
    auto colHolder = [&](int x, int a, int b) {
      return (double)cv::countNonZero(holder.col(x).rowRange(a, b)) / (b - a);
    };
    for (auto &f : sf) {
      if (!f.guessed || f.x1 <= f.x0 || f.y1 <= f.y0)
        continue;
      f.y0 = std::max(0, f.y0);
      f.y1 = std::min(H, f.y1);
      int maxY = (int)(0.15 * (f.y1 - f.y0)), maxX = (int)(0.15 * (f.x1 - f.x0));
      for (int n = 0; n < maxY && rowHolder(f.y1 - 1, f.x0, f.x1) > 0.5; ++n)
        --f.y1;
      for (int n = 0; n < maxY && rowHolder(f.y0, f.x0, f.x1) > 0.5; ++n)
        ++f.y0;
      for (int n = 0; n < maxX && colHolder(f.x1 - 1, f.y0, f.y1) > 0.5; ++n)
        --f.x1;
      for (int n = 0; n < maxX && colHolder(f.x0, f.y0, f.y1) > 0.5; ++n)
        ++f.x0;
    }

    // A coordenadas de la imagen original
    cv::Rect bounds(0, 0, img.cols, img.rows);
    for (auto &f : sf) {
      if (f.x1 <= f.x0)
        continue;
      cv::Rect r((int)std::lround(f.x0 / s), (int)std::lround(f.y0 / s),
                 (int)std::lround((f.x1 - f.x0) / s),
                 (int)std::lround((f.y1 - f.y0) / s));
      r &= bounds;
      if (r.area() > 0)
        result.push_back({si, r});
    }
  }
  return result;
}

cv::Mat autoLevels(const cv::Mat &frame, bool perChannel, double clipPct,
                   double margin) {
  CV_Assert(frame.depth() == CV_32F);
  const int nb = 16384; // resolución del histograma (más que 8 bits)
  int mx = (int)(frame.cols * margin), my = (int)(frame.rows * margin);
  cv::Mat core = frame(cv::Rect(mx, my, std::max(1, frame.cols - 2 * mx),
                                std::max(1, frame.rows - 2 * my)));
  std::vector<cv::Mat> ch;
  cv::split(core, ch);

  std::vector<double> lo(ch.size()), hi(ch.size());
  for (size_t c = 0; c < ch.size(); ++c) {
    std::vector<long> hist(nb, 0);
    long n = 0;
    for (int y = 0; y < ch[c].rows; ++y) {
      const float *p = ch[c].ptr<float>(y);
      for (int x = 0; x < ch[c].cols; ++x) {
        int b = (int)(std::min(1.f, std::max(0.f, p[x])) * (nb - 1));
        ++hist[b];
        ++n;
      }
    }
    long lowCount = (long)(n * clipPct / 100.0);
    long highCount = (long)(n * (100.0 - clipPct) / 100.0);
    long acc = 0;
    int bl = 0, bh = nb - 1;
    for (int b = 0; b < nb; ++b) {
      acc += hist[b];
      if (acc > lowCount) {
        bl = b;
        break;
      }
    }
    acc = 0;
    for (int b = 0; b < nb; ++b) {
      acc += hist[b];
      if (acc >= highCount) {
        bh = b;
        break;
      }
    }
    lo[c] = (double)bl / (nb - 1);
    hi[c] = (double)bh / (nb - 1);
  }

  if (!perChannel) {
    double l = *std::min_element(lo.begin(), lo.end());
    double h = *std::max_element(hi.begin(), hi.end());
    std::fill(lo.begin(), lo.end(), l);
    std::fill(hi.begin(), hi.end(), h);
  }

  std::vector<cv::Mat> all;
  cv::split(frame, all);
  for (size_t c = 0; c < all.size(); ++c) {
    double range = std::max(hi[c] - lo[c], 1e-6);
    all[c].convertTo(all[c], CV_32F, 1.0 / range, -lo[c] / range);
    cv::min(cv::max(all[c], 0.0), 1.0, all[c]);
  }
  cv::Mat out;
  cv::merge(all, out);
  return out;
}
