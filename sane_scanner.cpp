#include "sane_scanner.h" // <--- ESTO DEBE IR PRIMERO
#include <algorithm>
#include <cstring>
#include <iostream>
#include <sane/saneopts.h>

namespace {
// Resoluciones a probar cuando el driver da un rango en vez de una lista
const std::vector<int> kStdResolutions = {200,  400,  600,  800, 1200,
                                          1600, 2400, 3200, 4800, 6400};
} // namespace

bool ScanCaps::hasDepth(int dpi, int depth) const {
  auto it = depths.find(dpi);
  if (it == depths.end())
    return depth == 8;
  return std::find(it->second.begin(), it->second.end(), depth) !=
         it->second.end();
}

// Sin escáner detectado: lo que ofrece epv600 en la V600
ScanCaps ScanCaps::defaults() {
  ScanCaps c;
  c.resolutions = {200, 400, 600, 800, 1200, 1600, 3200, 6400};
  for (int r : c.resolutions)
    c.depths[r] = {8, 16};
  return c;
}

SaneScanner::SaneScanner() {
  SANE_Int version;
  sane_init(&version, nullptr);
}

SaneScanner::~SaneScanner() { sane_exit(); }

void SaneScanner::map_options(SANE_Handle handle) {
  option_map.clear();
  const SANE_Option_Descriptor *desc;
  SANE_Int num_options;
  sane_control_option(handle, 0, SANE_ACTION_GET_VALUE, &num_options, 0);
  for (int i = 1; i < num_options; ++i) {
    desc = sane_get_option_descriptor(handle, i);
    if (desc && desc->name)
      option_map[desc->name] = i;
  }
}

const SANE_Option_Descriptor *
SaneScanner::descriptor(SANE_Handle handle, const std::string &opt) {
  auto it = option_map.find(opt);
  if (it == option_map.end())
    return nullptr;
  // Se vuelve a pedir cada vez: cambia al cambiar otras opciones
  return sane_get_option_descriptor(handle, it->second);
}

bool SaneScanner::is_active(SANE_Handle handle, const std::string &opt) {
  const SANE_Option_Descriptor *d = descriptor(handle, opt);
  return d && SANE_OPTION_IS_ACTIVE(d->cap);
}

// Valores enteros que admite la opción. Lista: los de la lista. Rango: los
// candidatos que caen dentro.
std::vector<int> SaneScanner::allowed_values(SANE_Handle handle,
                                             const std::string &opt,
                                             const std::vector<int> &candidates) {
  std::vector<int> out;
  const SANE_Option_Descriptor *d = descriptor(handle, opt);
  if (!d || !SANE_OPTION_IS_ACTIVE(d->cap))
    return out;
  bool fixed = (d->type == SANE_TYPE_FIXED);
  auto toInt = [fixed](SANE_Word w) {
    return fixed ? (int)(SANE_UNFIX(w) + 0.5) : (int)w;
  };

  if (d->constraint_type == SANE_CONSTRAINT_WORD_LIST) {
    const SANE_Word *list = d->constraint.word_list;
    for (int i = 1; i <= list[0]; ++i)
      out.push_back(toInt(list[i]));
  } else if (d->constraint_type == SANE_CONSTRAINT_RANGE) {
    int lo = toInt(d->constraint.range->min);
    int hi = toInt(d->constraint.range->max);
    for (int v : candidates)
      if (v >= lo && v <= hi)
        out.push_back(v);
  } else {
    out = candidates;
  }
  std::sort(out.begin(), out.end());
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}

SANE_Status SaneScanner::set_str(SANE_Handle handle, const std::string &opt,
                                 const std::string &val) {
  if (option_map.find(opt) == option_map.end())
    return SANE_STATUS_INVAL;
  std::vector<char> buffer(val.begin(), val.end());
  buffer.push_back('\0');
  return sane_control_option(handle, option_map[opt], SANE_ACTION_SET_VALUE,
                             buffer.data(), 0);
}

SANE_Status SaneScanner::set_fix(SANE_Handle handle, const std::string &opt,
                                 double val) {
  if (option_map.find(opt) == option_map.end())
    return SANE_STATUS_INVAL;
  SANE_Word fixed = SANE_FIX(val);
  return sane_control_option(handle, option_map[opt], SANE_ACTION_SET_VALUE,
                             &fixed, 0);
}

// Respeta el tipo real de la opción (INT o FIXED según el backend)
SANE_Status SaneScanner::set_number(SANE_Handle handle, const std::string &opt,
                                    int val) {
  const SANE_Option_Descriptor *d = descriptor(handle, opt);
  if (!d)
    return SANE_STATUS_UNSUPPORTED;
  SANE_Word w = (d->type == SANE_TYPE_FIXED) ? SANE_FIX((double)val)
                                             : (SANE_Word)val;
  SANE_Int info = 0;
  SANE_Status st = sane_control_option(handle, option_map[opt],
                                       SANE_ACTION_SET_VALUE, &w, &info);
  // El driver puede redondear a otro valor sin dar error
  if (st == SANE_STATUS_GOOD && (info & SANE_INFO_INEXACT))
    return SANE_STATUS_INVAL;
  return st;
}

SANE_Status SaneScanner::set_resolution(SANE_Handle handle, int dpi) {
  if (option_map.count("resolution"))
    return set_number(handle, "resolution", dpi);
  return set_number(handle, "x-resolution", dpi);
}

SANE_Handle SaneScanner::open_device(QString &deviceName, QString &errorMsg) {
  const SANE_Device **device_list;
  if (sane_get_devices(&device_list, SANE_FALSE) != SANE_STATUS_GOOD ||
      !device_list[0]) {
    errorMsg = "No scanners found.";
    return nullptr;
  }

  // Prioridad: epv600 (fork de epkowa para la V600) > epkowa > epsonscan2.
  // epsonscan2 no ofrece la unidad de transparencias en la V600.
  int index = -1, epv600 = -1, epkowa = -1, epson2 = -1;
  for (int i = 0; device_list[i]; ++i) {
    std::string name = device_list[i]->name;
    if (name.rfind("epv600:", 0) == 0)
      epv600 = i;
    else if (name.find("epkowa") != std::string::npos)
      epkowa = i;
    else if (name.find("epsonscan2") != std::string::npos)
      epson2 = i;
  }

  if (epv600 != -1)
    index = epv600;
  else if (epkowa != -1)
    index = epkowa;
  else if (epson2 != -1)
    index = epson2;
  else {
    errorMsg = "No compatible Epson driver found.";
    return nullptr;
  }

  deviceName = device_list[index]->name;
  SANE_Handle handle;
  if (sane_open(device_list[index]->name, &handle) != SANE_STATUS_GOOD) {
    errorMsg = QString("Failed to open the device %1.").arg(deviceName);
    return nullptr;
  }
  map_options(handle);
  return handle;
}

// Máximo de una opción numérica con rango (0 si no hay)
double SaneScanner::option_max(SANE_Handle handle, const std::string &opt) {
  const SANE_Option_Descriptor *d = descriptor(handle, opt);
  if (!d || d->constraint_type != SANE_CONSTRAINT_RANGE)
    return 0;
  return d->type == SANE_TYPE_FIXED ? SANE_UNFIX(d->constraint.range->max)
                                    : (double)d->constraint.range->max;
}

// Unidad de transparencias, tipo de película y color. invertedByDriver = el
// driver invierte el negativo él mismo.
bool SaneScanner::setup_tpu(SANE_Handle handle, const QString &deviceName,
                            bool negative, bool &invertedByDriver,
                            QString &errorMsg) {
  if (set_str(handle, "source", "Transparency Unit") != SANE_STATUS_GOOD &&
      set_str(handle, "source", "TPU") != SANE_STATUS_GOOD) {
    errorMsg = QString("Could not select the transparency unit on %1.")
                   .arg(deviceName);
    return false;
  }
  bool hasFilmType = is_active(handle, "film-type");
  if (hasFilmType &&
      set_str(handle, "film-type", negative ? "Negative Film" : "Positive Film") !=
          SANE_STATUS_GOOD)
    hasFilmType = false;
  invertedByDriver = negative && hasFilmType;
  set_str(handle, "scan-area", "Manual");
  set_str(handle, "mode", "Color");
  return true;
}

ScanCaps SaneScanner::query_caps(QString &errorMsg) {
  ScanCaps caps;
  QString name;
  SANE_Handle handle = open_device(name, errorMsg);
  if (!handle)
    return caps;

  if (!setup_tpu(handle, name, true, caps.filmType, errorMsg)) {
    sane_close(handle);
    return caps;
  }
  // Zona máxima de la unidad de transparencias
  double w = option_max(handle, option_map.count("br-x") ? "br-x" : "x");
  double h = option_max(handle, option_map.count("br-y") ? "br-y" : "y");
  if (w > 0 && h > 0) {
    caps.tpuWidthMm = w;
    caps.tpuHeightMm = h;
  }

  std::string resOpt =
      option_map.count("resolution") ? "resolution" : "x-resolution";
  caps.resolutions = allowed_values(handle, resOpt, kStdResolutions);

  // La profundidad disponible puede depender de la resolución
  for (int dpi : caps.resolutions) {
    std::vector<int> d;
    if (set_resolution(handle, dpi) == SANE_STATUS_GOOD) {
      if (option_map.count("depth") && is_active(handle, "depth")) {
        for (int v : allowed_values(handle, "depth", {8, 16}))
          if (v == 8 || v == 16)
            d.push_back(v);
      } else {
        d.push_back(8);
      }
    }
    if (!d.empty())
      caps.depths[dpi] = d;
  }
  sane_close(handle);

  // Quitar resoluciones que no se han podido seleccionar
  caps.resolutions.erase(
      std::remove_if(caps.resolutions.begin(), caps.resolutions.end(),
                     [&caps](int r) { return !caps.depths.count(r); }),
      caps.resolutions.end());

  if (caps.resolutions.empty()) {
    errorMsg = QString("%1 reports no usable resolution.").arg(name);
    return caps;
  }
  caps.device = name;
  caps.detected = true;
  return caps;
}

// Nota: se ejecuta en un hilo de trabajo; no debe tocar la UI.
cv::Mat SaneScanner::scan_area(int dpi, int depth, bool negative, double x_mm,
                               double y_mm, double width_mm, double height_mm,
                               bool &invertedByDriver, QString &errorMsg) {
  invertedByDriver = false;
  QString name;
  SANE_Handle handle = open_device(name, errorMsg);
  if (!handle)
    return cv::Mat();

  // Configuración Hardware (el orden importa: el modo reinicia la profundidad)
  if (!setup_tpu(handle, name, negative, invertedByDriver, errorMsg)) {
    sane_close(handle);
    return cv::Mat();
  }
  if (set_resolution(handle, dpi) != SANE_STATUS_GOOD) {
    sane_close(handle);
    errorMsg =
        QString("Resolution of %1 dpi not supported by %2.").arg(dpi).arg(name);
    return cv::Mat();
  }
  if (option_map.count("depth") && is_active(handle, "depth")) {
    if (set_number(handle, "depth", depth) != SANE_STATUS_GOOD) {
      sane_close(handle);
      errorMsg = QString("%1-bit depth not supported at %2 dpi by %3.")
                     .arg(depth)
                     .arg(dpi)
                     .arg(name);
      return cv::Mat();
    }
  } else if (depth != 8) {
    sane_close(handle);
    errorMsg = QString("%1 does not offer %2-bit scans.").arg(name).arg(depth);
    return cv::Mat();
  }

  // --- GEOMETRÍA ---
  double X = x_mm;
  double Y = y_mm;
  double W = width_mm;
  double H = height_mm;

  if (option_map.count("tl-x")) {
    set_fix(handle, "tl-x", X);
    set_fix(handle, "tl-y", Y);
    set_fix(handle, "br-x", X + W);
    set_fix(handle, "br-y", Y + H);
  } else {
    set_fix(handle, "l", X);
    set_fix(handle, "t", Y);
    set_fix(handle, "x", W);
    set_fix(handle, "y", H);
  }

  if (sane_start(handle) != SANE_STATUS_GOOD) {
    sane_close(handle);
    errorMsg = "Failed to start the scan (sane_start).";
    return cv::Mat();
  }

  SANE_Parameters params;
  if (sane_get_parameters(handle, &params) != SANE_STATUS_GOOD) {
    sane_cancel(handle);
    sane_close(handle);
    errorMsg = "Could not read the scan parameters.";
    return cv::Mat();
  }

  // Formatos soportados: RGB entrelazado o gris, 8 o 16 bits.
  int channels;
  if (params.format == SANE_FRAME_RGB)
    channels = 3;
  else if (params.format == SANE_FRAME_GRAY)
    channels = 1;
  else
    channels = 0;

  if (channels == 0 || (params.depth != 8 && params.depth != 16) ||
      params.pixels_per_line <= 0 || params.bytes_per_line <= 0) {
    sane_cancel(handle);
    sane_close(handle);
    errorMsg = QString("Unsupported scan format (format %1, %2 bits).")
                   .arg(params.format)
                   .arg(params.depth);
    return cv::Mat();
  }

  const int bytesPerSample = params.depth / 8;
  const size_t pixelBytes =
      (size_t)params.pixels_per_line * channels * bytesPerSample;
  const size_t lineBytes = params.bytes_per_line; // puede incluir relleno
  if (lineBytes < pixelBytes) {
    sane_cancel(handle);
    sane_close(handle);
    errorMsg = "Inconsistent scan parameters (bytes_per_line).";
    return cv::Mat();
  }

  const int depthType = (params.depth == 16) ? CV_16U : CV_8U;
  const int type = CV_MAKETYPE(depthType, channels);

  // Se lee directamente línea a línea en el cv::Mat final (sin buffer
  // intermedio del tamaño de toda la imagen). Si el driver no conoce el
  // número de líneas (params.lines == -1) la imagen crece según llegan.
  cv::Mat img(0, params.pixels_per_line, type);
  if (params.lines > 0)
    img.reserve(params.lines);

  std::vector<SANE_Byte> lineBuf(lineBytes);
  cv::Mat rowView(1, params.pixels_per_line, type, lineBuf.data());
  cv::Mat rowBgr;
  size_t filled = 0;

  SANE_Byte data[131072];
  SANE_Status status;
  for (;;) {
    SANE_Int len = 0;
    status = sane_read(handle, data, sizeof(data), &len);
    if (status != SANE_STATUS_GOOD)
      break;

    size_t pos = 0;
    while (pos < (size_t)len) {
      size_t n = std::min(lineBytes - filled, (size_t)len - pos);
      std::memcpy(lineBuf.data() + filled, data + pos, n);
      filled += n;
      pos += n;
      if (filled == lineBytes) {
        if (channels == 3) {
          cv::cvtColor(rowView, rowBgr, cv::COLOR_RGB2BGR);
          img.push_back(rowBgr);
        } else {
          img.push_back(rowView);
        }
        filled = 0;
      }
    }
  }

  sane_cancel(handle);
  sane_close(handle);

  if (status != SANE_STATUS_EOF) {
    errorMsg = QString("Read error: %1").arg(sane_strstatus(status));
    return cv::Mat();
  }
  if (img.rows == 0 || (params.lines > 0 && img.rows < params.lines)) {
    errorMsg = QString("Incomplete read (%1 of %2 lines).")
                   .arg(img.rows)
                   .arg(params.lines);
    return cv::Mat();
  }

  return img;
}
