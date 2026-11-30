#ifndef SANE_SCANNER_H
#define SANE_SCANNER_H

#include <QString>
#include <map>
#include <opencv2/opencv.hpp> // <--- ESTO ES CRUCIAL PARA cv::Mat
#include <sane/sane.h>
#include <string>
#include <vector>

// Lo que el driver permite con la unidad de transparencias
struct ScanCaps {
  bool detected = false;        // false = valores por defecto (sin escáner)
  QString device;               // nombre SANE del dispositivo
  std::vector<int> resolutions; // dpi, de menor a mayor
  std::map<int, std::vector<int>> depths; // bits por muestra por resolución
  bool filmType = false; // el driver invierte negativos (--film-type)
  double tpuWidthMm = 68.58;   // zona máxima de la unidad de transparencias
  double tpuHeightMm = 242.316;

  bool hasDepth(int dpi, int depth) const;
  static ScanCaps defaults();
};

class SaneScanner {
public:
  SaneScanner();
  ~SaneScanner();

  // Abre el escáner y consulta resoluciones y profundidades disponibles.
  // Se ejecuta en un hilo de trabajo; no debe tocar la UI.
  ScanCaps query_caps(QString &errorMsg);

  // Escanea una zona (mm) de la unidad de transparencias. negative: película
  // negativa (si no, positiva/diapositiva). invertedByDriver indica si el
  // driver ya ha pasado el negativo a positivo (--film-type).
  cv::Mat scan_area(int dpi, int depth, bool negative, double x_mm,
                    double y_mm, double width_mm, double height_mm,
                    bool &invertedByDriver, QString &errorMsg);

private:
  std::map<std::string, int> option_map;

  SANE_Handle open_device(QString &deviceName, QString &errorMsg);
  bool setup_tpu(SANE_Handle handle, const QString &deviceName, bool negative,
                 bool &invertedByDriver, QString &errorMsg);
  double option_max(SANE_Handle handle, const std::string &opt);
  void map_options(SANE_Handle handle);
  const SANE_Option_Descriptor *descriptor(SANE_Handle handle,
                                           const std::string &opt);
  bool is_active(SANE_Handle handle, const std::string &opt);
  std::vector<int> allowed_values(SANE_Handle handle, const std::string &opt,
                                  const std::vector<int> &candidates);
  SANE_Status set_str(SANE_Handle handle, const std::string &opt,
                      const std::string &val);
  SANE_Status set_fix(SANE_Handle handle, const std::string &opt, double val);
  SANE_Status set_number(SANE_Handle handle, const std::string &opt, int val);
  SANE_Status set_resolution(SANE_Handle handle, int dpi);
};

#endif
