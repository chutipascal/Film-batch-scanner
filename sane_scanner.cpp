#include "sane_scanner.h"
#include <QCoreApplication>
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
    if (desc->name)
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

  SANE_Word val = dpi;
  // Intentar primero como entero (SANE_INT)
  if (sane_control_option(handle, option_map[opt], SANE_ACTION_SET_VALUE, &val,
                          0) != SANE_STATUS_GOOD) {
    // Si falla, intentar como punto fijo (SANE_FIXED)
    val = SANE_FIX((double)dpi);
    sane_control_option(handle, option_map[opt], SANE_ACTION_SET_VALUE, &val,
                        0);
  }
}

cv::Mat SaneScanner::scan_strip(int dpi, double x_mm, QString &errorMsg) {
  const SANE_Device **device_list;
  if (sane_get_devices(&device_list, SANE_FALSE) != SANE_STATUS_GOOD ||
      !device_list[0]) {
    errorMsg = "No se encontraron escáneres.";
    return cv::Mat();
  }

  // Buscamos preferiblemente el driver 'epkowa'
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

  // --- CONFIGURACIÓN DE HARDWARE ---

  // 1. Activar Transparencias
  if (set_str(handle, "source", "Transparency Unit") != SANE_STATUS_GOOD)
    set_str(handle, "source", "TPU");

  // 2. Modo Color y Manual
  set_str(handle, "scan-area", "Manual");
  set_str(handle, "mode", "Color");

  // 3. Resolución (DPI dinámico)
  set_resolution(handle, dpi);

  // --- GEOMETRÍA VARIABLE ---
  // Usamos x_mm que viene como argumento (2.5 para tira 1, 39.5 para tira 2)
  double X = x_mm;
  double Y = 0.0;   // Empezamos arriba del todo
  double W = 24.0;  // Ancho estándar de 35mm
  double H = 240.0; // Largo suficiente para 6 fotos

  // Configuramos coordenadas según soporte el driver (esquinas o top-left +
  // dimensiones)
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

  // --- INICIAR ESCANEO ---
  if (sane_start(handle) != SANE_STATUS_GOOD) {
    sane_close(handle);
    errorMsg = "Error al iniciar el motor (sane_start).";
    return cv::Mat();
  }

  SANE_Parameters params;
  sane_get_parameters(handle, &params);

  // Determinar tipo de imagen
  int type = (params.depth == 16) ? CV_16UC3 : CV_8UC3;
  cv::Mat img(params.lines, params.pixels_per_line, type);

  std::vector<uint8_t> buffer;
  SANE_Int len;
  // Buffer de 128KB para lectura por bloques
  SANE_Byte data[131072];

  // Bucle de lectura
  while (sane_read(handle, data, sizeof(data), &len) == SANE_STATUS_GOOD) {
    buffer.insert(buffer.end(), data, data + len);
    // Mantiene la interfaz viva durante el escaneo
    if (buffer.size() % (2 * 1024 * 1024) == 0)
      QCoreApplication::processEvents();
  }

  sane_cancel(handle);
  sane_close(handle);

  // Verificar integridad
  if (buffer.size() < img.total() * img.elemSize()) {
    errorMsg = "Lectura incompleta (Buffer insuficiente).";
    return cv::Mat();
  }

  // Copiar datos crudos a Mat de OpenCV
  std::memcpy(img.data, buffer.data(), img.total() * img.elemSize());

  // Convertir de RGB a BGR (OpenCV usa BGR por defecto)
  if (params.format == SANE_FRAME_RGB)
    cv::cvtColor(img, img, cv::COLOR_RGB2BGR);

  return img;
}
