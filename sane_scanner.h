#ifndef SANE_SCANNER_H
#define SANE_SCANNER_H

#include <QString>
#include <map>
#include <opencv2/opencv.hpp>
#include <sane/sane.h>
#include <string>
#include <vector>

class SaneScanner {
public:
  SaneScanner();
  ~SaneScanner();

  // Ahora pedimos DPI y la posición X de inicio
  cv::Mat scan_strip(int dpi, double x_mm, QString &errorMsg);

private:
  std::map<std::string, int> option_map;

  void map_options(SANE_Handle handle);
  SANE_Status set_str(SANE_Handle handle, const std::string &opt,
                      const std::string &val);
  SANE_Status set_fix(SANE_Handle handle, const std::string &opt, double val);
  void set_resolution(SANE_Handle handle, int dpi);
};

#endif
