#include "sane_scanner.h" // <--- ESTO DEBE IR PRIMERO
#include <algorithm>
#include <cstring>
#include <iostream>
#include <sane/saneopts.h>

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

void SaneScanner::set_resolution(SANE_Handle handle, int dpi) {
  std::string opt = "resolution";
  if (option_map.find(opt) == option_map.end())
    opt = "x-resolution";
  if (option_map.find(opt) == option_map.end())
    return;

  // Respetar el tipo real de la opción (INT o FIXED según el backend)
  int idx = option_map[opt];
  const SANE_Option_Descriptor *desc = sane_get_option_descriptor(handle, idx);
  SANE_Word val = (desc && desc->type == SANE_TYPE_FIXED) ? SANE_FIX((double)dpi)
                                                         : (SANE_Word)dpi;
  sane_control_option(handle, idx, SANE_ACTION_SET_VALUE, &val, 0);
}

// Nota: se ejecuta en un hilo de trabajo; no debe tocar la UI.
cv::Mat SaneScanner::scan_strip(int dpi, double x_mm, double width_mm,
                                QString &errorMsg) {
  const SANE_Device **device_list;
  if (sane_get_devices(&device_list, SANE_FALSE) != SANE_STATUS_GOOD ||
      !device_list[0]) {
    errorMsg = "No se encontraron escáneres.";
    return cv::Mat();
  }

  int index = -1, epkowa = -1, epson2 = -1;
  for (int i = 0; device_list[i]; ++i) {
    std::string name = device_list[i]->name;
    if (name.find("epkowa") != std::string::npos)
      epkowa = i;
    else if (name.find("epsonscan2") != std::string::npos)
      epson2 = i;
  }

  if (epkowa != -1)
    index = epkowa;
  else if (epson2 != -1)
    index = epson2;
  else {
    errorMsg = "No se encontró driver Epson compatible.";
    return cv::Mat();
  }

  SANE_Handle handle;
  if (sane_open(device_list[index]->name, &handle) != SANE_STATUS_GOOD) {
    errorMsg = "Error al abrir el dispositivo.";
    return cv::Mat();
  }

  map_options(handle);

  // Configuración Hardware
  if (set_str(handle, "source", "Transparency Unit") != SANE_STATUS_GOOD)
    set_str(handle, "source", "TPU");

  set_str(handle, "scan-area", "Manual");
  set_str(handle, "mode", "Color");
  set_resolution(handle, dpi);

  // --- GEOMETRÍA ---
  double X = x_mm;
  double Y = 0.0;

  // Si width_mm es positivo, lo usamos. Si no, defecto 24mm.
  double W = (width_mm > 0) ? width_mm : 24.0;

  double H = 240.0; // Largo suficiente para 6 fotos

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
    errorMsg = "Error al iniciar el motor (sane_start).";
    return cv::Mat();
  }

  SANE_Parameters params;
  if (sane_get_parameters(handle, &params) != SANE_STATUS_GOOD) {
    sane_cancel(handle);
    sane_close(handle);
    errorMsg = "No se pudieron leer los parámetros del escaneo.";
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
    errorMsg = QString("Formato de escaneo no soportado (formato %1, %2 bits).")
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
    errorMsg = "Parámetros de escaneo inconsistentes (bytes_per_line).";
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
    errorMsg = QString("Error durante la lectura: %1")
                   .arg(sane_strstatus(status));
    return cv::Mat();
  }
  if (img.rows == 0 || (params.lines > 0 && img.rows < params.lines)) {
    errorMsg = QString("Lectura incompleta (%1 de %2 líneas).")
                   .arg(img.rows)
                   .arg(params.lines);
    return cv::Mat();
  }

  return img;
}
