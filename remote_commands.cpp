// Órdenes del control remoto (las usa el servidor MCP, mcp/visor_mcp.py).
// Cada orden actúa sobre la ventana abierta igual que lo haría el usuario
// (mueve los controles, pulsa los botones), así que todo se ve en la app.

#include "photo_editor.h"
#include "scanner_app.h"
#include <QFileInfo>
#include <QJsonArray>
#include <QSet>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace {
// Nombres de los tipos de película, en el orden del selector (FilmKind)
const char *kFilmNames[] = {"bw_negative", "color_negative", "color_slide"};
const int kFilmCount = 3;

// Órdenes que se pueden atender mientras se escanea o procesa
const QSet<QString> kReadOnly = {"ping", "get_status", "get_settings",
                                 "list_photos", "get_photo"};

QJsonObject checkState(const QCheckBox *chk, bool wanted) {
  QJsonObject o;
  o["value"] = chk->isChecked();
  o["wanted"] = wanted; // preferencia guardada (aunque esté en gris)
  o["enabled"] = chk->isEnabled();
  if (!chk->isEnabled())
    o["why_disabled"] = chk->toolTip();
  return o;
}

QJsonObject adjustmentsJson(const PhotoEditor::Adjustments &a) {
  QJsonObject o;
  o["brightness"] = a.brightness;
  o["contrast"] = a.contrast;
  o["gamma"] = a.gamma;
  o["red"] = a.red;
  o["blue"] = a.blue;
  return o;
}
} // namespace

// --- ESTADO ---
QJsonObject ScannerApp::remoteSettings() const {
  QJsonObject s;
  s["dpi"] = cmbDpi->currentText().toInt();
  int film = cmbFilmType->currentIndex();
  s["film_type"] = (film >= 0 && film < kFilmCount) ? kFilmNames[film] : "";
  s["frame"] = rbMedium->isChecked()      ? "medium"
               : rbHalfFrame->isChecked() ? "half"
                                          : "full";
  s["depth16"] = checkState(chk16Bit, m_want16Bit);
  s["dust"] = checkState(chkDust, m_wantDust);
  s["detect"] = checkState(chkDetect, m_wantDetect);
  s["save_folder"] = m_currentSaveDir;
  s["save_raw"] = chkSaveRaw->isChecked();
  QJsonArray dpis;
  for (int r : m_caps.resolutions)
    dpis.append(r);
  s["available_dpi"] = dpis;
  return s;
}

QJsonObject ScannerApp::remoteStatus() const {
  QJsonObject st;
  st["busy"] = m_busy;
  st["scanning"] = m_scanActive;
  st["detecting"] = m_detectActive;
  st["status_text"] = lblStatus->text();

  QJsonObject sc;
  sc["detected"] = m_caps.detected;
  sc["device"] = m_caps.device;
  sc["driver_inverts_negatives"] = m_caps.filmType;
  QJsonObject depths;
  for (auto &d : m_caps.depths) {
    QJsonArray a;
    for (int v : d.second)
      a.append(v);
    depths[QString::number(d.first)] = a;
  }
  sc["depths_per_dpi"] = depths;
  sc["tpu_area_mm"] = QJsonArray{m_caps.tpuWidthMm, m_caps.tpuHeightMm};
  st["scanner"] = sc;

  st["settings"] = remoteSettings();
  st["photo_count"] = tabWidget->count();
  st["selected_photo"] = tabWidget->currentIndex();
  return st;
}

QJsonObject ScannerApp::photoInfo(int index) const {
  QJsonObject o;
  PhotoEditor *e = qobject_cast<PhotoEditor *>(tabWidget->widget(index));
  if (!e)
    return o;
  o["index"] = index;
  o["name"] = tabWidget->tabText(index);
  o["file_name"] = e->getFileName();
  o["info"] = e->infoText();
  cv::Size sz = e->imageSize();
  o["width"] = sz.width;
  o["height"] = sz.height;
  o["adjustments"] = adjustmentsJson(e->adjustments());
  o["selected"] = (index == tabWidget->currentIndex());
  return o;
}

QJsonArray ScannerApp::photoList() const {
  QJsonArray a;
  for (int i = 0; i < tabWidget->count(); ++i)
    a.append(photoInfo(i));
  return a;
}

// Una foto por índice (desde 0) o por el nombre de su pestaña ("1-3", "S2")
int ScannerApp::findPhoto(const QJsonValue &ref, QString *error) const {
  int n = tabWidget->count();
  if (n == 0) {
    *error = "there are no photos open; scan first";
    return -1;
  }
  if (ref.isDouble()) {
    int i = ref.toInt(-1);
    if (i >= 0 && i < n)
      return i;
    *error = QString("photo index %1 out of range (0..%2)").arg(i).arg(n - 1);
    return -1;
  }
  QString name = ref.toString();
  for (int i = 0; i < n; ++i)
    if (tabWidget->tabText(i) == name)
      return i;
  QStringList names;
  for (int i = 0; i < n; ++i)
    names << tabWidget->tabText(i);
  *error = QString("no photo '%1' (open: %2)").arg(name, names.join(", "));
  return -1;
}

QString ScannerApp::photoJpegBase64(PhotoEditor *editor, int maxSize,
                                    bool raw) const {
  cv::Mat img;
  if (raw) {
    // El RAW tal cual del escáner, pasado a 8 bits solo para la vista previa
    const cv::Mat &r = editor->rawImage();
    if (r.empty())
      return QString();
    if (r.depth() == CV_16U)
      r.convertTo(img, CV_8U, 1.0 / 257.0);
    else
      img = r.clone();
  } else {
    img = editor->getProcessedImage();
  }
  if (img.empty())
    return QString();
  maxSize = std::max(64, std::min(maxSize, 4096));
  double scale = (double)maxSize / std::max(img.cols, img.rows);
  if (scale < 1.0)
    cv::resize(img, img, cv::Size(), scale, scale, cv::INTER_AREA);
  std::vector<uchar> buf;
  cv::imencode(".jpg", img, buf, {cv::IMWRITE_JPEG_QUALITY, 85});
  return QString::fromLatin1(
      QByteArray((const char *)buf.data(), (int)buf.size()).toBase64());
}

// --- CAMBIAR AJUSTES (a través de los controles, como el usuario) ---
QString ScannerApp::remoteSetSettings(const QJsonObject &args,
                                      QStringList *warnings) {
  // 1) Validar todo antes de tocar nada
  int filmIdx = -1;
  if (args.contains("film_type")) {
    QString f = args["film_type"].toString();
    for (int i = 0; i < kFilmCount; ++i)
      if (f == kFilmNames[i])
        filmIdx = i;
    if (filmIdx < 0)
      return "film_type must be bw_negative, color_negative or color_slide";
  }
  int dpiIdx = -1;
  if (args.contains("dpi")) {
    dpiIdx = cmbDpi->findText(QString::number(args["dpi"].toInt()));
    if (dpiIdx < 0) {
      QStringList avail;
      for (int r : m_caps.resolutions)
        avail << QString::number(r);
      return "dpi not offered by the driver; available: " + avail.join(", ");
    }
  }
  if (args.contains("frame")) {
    QString fr = args["frame"].toString();
    if (fr != "full" && fr != "half" && fr != "medium")
      return "frame must be full, half or medium";
  }
  if (args.contains("save_folder") &&
      !QDir(args["save_folder"].toString()).exists())
    return "save_folder does not exist: " + args["save_folder"].toString();

  // 2) Aplicar: tipo y resolución primero, porque de ellos depende si las
  // casillas están disponibles
  if (filmIdx >= 0)
    cmbFilmType->setCurrentIndex(filmIdx);
  if (dpiIdx >= 0)
    cmbDpi->setCurrentIndex(dpiIdx);
  if (args.contains("frame")) {
    QString fr = args["frame"].toString();
    if (cmbFilmType->currentIndex() == 2 && fr != "medium")
      warnings->append("full/half frame is not used with mounted slides");
    (fr == "medium" ? rbMedium : fr == "half" ? rbHalfFrame : rbFullFrame)
        ->setChecked(true);
  }

  struct {
    const char *key;
    QCheckBox *chk;
    bool *want;
  } checks[] = {{"depth16", chk16Bit, &m_want16Bit},
                {"dust", chkDust, &m_wantDust},
                {"detect", chkDetect, &m_wantDetect}};
  for (auto &c : checks) {
    if (!args.contains(c.key))
      continue;
    bool v = args[c.key].toBool();
    if (c.chk->isEnabled()) {
      c.chk->setChecked(v); // la señal guarda la preferencia y la config
    } else {
      // Igual que en la interfaz: se recuerda, pero ahora está en gris
      *c.want = v;
      saveConfig();
      if (c.chk->isChecked() != v)
        warnings->append(QString("%1 saved as %2 but not usable now: %3")
                             .arg(c.key)
                             .arg(v ? "true" : "false")
                             .arg(c.chk->toolTip()));
    }
  }
  updateOptionStates();

  if (args.contains("save_raw"))
    chkSaveRaw->setChecked(args["save_raw"].toBool()); // la señal lo guarda

  if (args.contains("save_folder")) {
    m_currentSaveDir = QDir(args["save_folder"].toString()).absolutePath();
    btnSaveAuto->setToolTip("Saves to: " + m_currentSaveDir);
    saveConfig();
  }
  return QString();
}

// --- RESPUESTAS PENDIENTES ---
void ScannerApp::finishRemoteScan(const QString &error, const QString &note) {
  m_scanRemote = false;
  QJsonObject r;
  if (error.isEmpty()) {
    r["photos"] = photoList();
    r["status_text"] = lblStatus->text();
    if (!note.isEmpty())
      r["note"] = note;
  }
  std::vector<RemoteControl::Reply> replies;
  replies.swap(m_scanReplies);
  for (auto &rep : replies)
    rep(r, error);
}

void ScannerApp::finishRemoteDetect() {
  std::vector<RemoteControl::Reply> replies;
  replies.swap(m_detectReplies);
  QJsonObject st = remoteStatus();
  for (auto &rep : replies)
    rep(st, m_caps.detected ? QString()
                            : "scanner not detected: " + lblStatus->text());

  // Atender las órdenes que esperaban a que terminara la detección
  std::vector<QueuedRemote> queued;
  queued.swap(m_queuedRemote);
  for (auto &q : queued)
    handleRemote(q.cmd, q.args, q.reply);
}

// --- DISPATCH ---
void ScannerApp::handleRemote(const QString &cmd, const QJsonObject &args,
                              RemoteControl::Reply reply) {
  if (m_busy && !kReadOnly.contains(cmd)) {
    // Detectando el escáner (al arrancar o con el botón): esperar a que
    // termine. Escaneando (puede tardar minutos): responder ocupado.
    if (m_detectActive && !m_scanActive && cmd != "detect_scanner") {
      m_queuedRemote.push_back({cmd, args, reply});
      return;
    }
    reply({}, "the application is busy (" + lblStatus->text() +
                  "); try again when it finishes");
    return;
  }

  if (cmd == "ping") {
    reply({{"app", "visor_v600"}, {"socket", m_remote->socketPath()}}, "");

  } else if (cmd == "get_status") {
    reply(remoteStatus(), "");

  } else if (cmd == "get_settings") {
    reply(remoteSettings(), "");

  } else if (cmd == "set_settings") {
    QStringList warnings;
    QString err = remoteSetSettings(args, &warnings);
    if (!err.isEmpty()) {
      reply({}, err);
      return;
    }
    QJsonObject r = remoteSettings();
    if (!warnings.isEmpty())
      r["warnings"] = QJsonArray::fromStringList(warnings);
    reply(r, "");

  } else if (cmd == "detect_scanner") {
    m_detectReplies.push_back(reply);
    startDetect(); // responde en onDetectFinished

  } else if (cmd == "scan") {
    QString target = args["target"].toString("all");
    bool slides = cmbFilmType->currentIndex() == 2;
    QPushButton *btn = nullptr;
    if (target == "strip1")
      btn = btnScanStrip1;
    else if (target == "strip2")
      btn = btnScanStrip2;
    else if (target == "all" || target == "slides")
      btn = btnScanDual;
    else {
      reply({}, "target must be strip1, strip2, all or slides");
      return;
    }
    if (target == "slides" && !slides) {
      reply({}, "film_type is not color_slide; change it with set_settings "
                "first");
      return;
    }
    if (!btn->isEnabled()) {
      reply({}, "cannot scan " + target + " now: " + btn->toolTip());
      return;
    }
    m_scanReplies.push_back(reply);
    m_scanRemote = true;
    btn->click(); // el mismo camino que el botón; responde al terminar
    if (!m_scanActive) {
      m_scanReplies.pop_back();
      m_scanRemote = false;
      reply({}, "the scan did not start");
    }

  } else if (cmd == "list_photos") {
    reply({{"photos", photoList()}, {"selected", tabWidget->currentIndex()}},
          "");

  } else if (cmd == "get_photo" || cmd == "adjust_photo") {
    QString err;
    int idx = findPhoto(args["photo"], &err);
    if (idx < 0) {
      reply({}, err);
      return;
    }
    PhotoEditor *e = qobject_cast<PhotoEditor *>(tabWidget->widget(idx));
    // Mostrar en la app la foto con la que se está trabajando
    if (args["select"].toBool(true))
      tabWidget->setCurrentIndex(idx);

    if (cmd == "adjust_photo") {
      PhotoEditor::Adjustments a = args["reset"].toBool(false)
                                       ? PhotoEditor::defaultAdjustments()
                                       : e->adjustments();
      if (args.contains("brightness"))
        a.brightness = args["brightness"].toInt();
      if (args.contains("contrast"))
        a.contrast = args["contrast"].toDouble();
      if (args.contains("gamma"))
        a.gamma = args["gamma"].toDouble();
      if (args.contains("red"))
        a.red = args["red"].toDouble();
      if (args.contains("blue"))
        a.blue = args["blue"].toDouble();
      e->setAdjustments(a);
      // Giro en cuartos de vuelta a la derecha (negativo = a la izquierda)
      int turns = ((args["rotate"].toInt(0) % 4) + 4) % 4;
      for (int i = 0; i < turns; ++i)
        e->rotateRight();
      if (args["mirror"].toBool(false))
        e->flipMirror();
    }

    QJsonObject r = photoInfo(idx);
    if (cmd == "get_photo" || args["include_image"].toBool(true)) {
      // version: "processed" (como se ve en la pestaña) o "raw" (sin procesar)
      QString version = args["version"].toString("processed");
      if (version != "processed" && version != "raw") {
        reply({}, "version must be processed or raw");
        return;
      }
      bool raw = (version == "raw");
      if (raw && e->rawImage().empty()) {
        reply({}, "this photo has no RAW image");
        return;
      }
      QString b64 = photoJpegBase64(e, args["max_size"].toInt(1024), raw);
      if (!b64.isEmpty()) {
        r["image_jpeg_base64"] = b64;
        r["image_version"] = version;
        if (raw)
          r["raw_bit_depth"] = e->rawImage().depth() == CV_16U ? 16 : 8;
      }
    }
    reply(r, "");

  } else if (cmd == "close_photo") {
    QString err;
    int idx = findPhoto(args["photo"], &err);
    if (idx < 0) {
      reply({}, err);
      return;
    }
    QString name = tabWidget->tabText(idx);
    closeTab(idx);
    reply({{"closed", name}, {"photos", photoList()}}, "");

  } else if (cmd == "save_photos") {
    PhotoEditor *only = nullptr;
    if (args.contains("photo")) {
      QString err;
      int idx = findPhoto(args["photo"], &err);
      if (idx < 0) {
        reply({}, err);
        return;
      }
      only = qobject_cast<PhotoEditor *>(tabWidget->widget(idx));
    } else if (tabWidget->count() == 0) {
      reply({}, "there are no photos open to save");
      return;
    }
    QString folder = args["folder"].toString(m_currentSaveDir);
    QDir dir(folder);
    if (!dir.exists()) {
      reply({}, "folder does not exist: " + folder);
      return;
    }
    if (args["set_default"].toBool(false)) {
      m_currentSaveDir = dir.absolutePath();
      btnSaveAuto->setToolTip("Saves to: " + m_currentSaveDir);
      saveConfig();
    }
    QString err;
    // raw: lo pedido, o lo que diga la casilla de la app
    bool raw = args.contains("raw") ? args["raw"].toBool()
                                    : chkSaveRaw->isChecked();
    QStringList saved = saveAllTo(dir, only, &err, raw);
    lblStatus->setText(QString("Saved %1 photos to %2")
                           .arg(saved.size())
                           .arg(dir.absolutePath()));
    lblStatus->setStyleSheet("color: green; font-weight: bold;");
    QJsonObject r{{"saved", QJsonArray::fromStringList(saved)},
                  {"folder", dir.absolutePath()}};
    // Si algo falló a medias, se informa del error (lo guardado queda)
    reply(r, err.isEmpty() ? QString()
                           : QString("%1 (saved %2 before the error)")
                                 .arg(err)
                                 .arg(saved.size()));

  } else if (cmd == "open_in_editor") {
    // La foto indicada o la activa; su RAW se guarda como SCNnnnnnn.tif en
    // la carpeta de guardado y se abre en el programa
    QString app = args["app"].toString();
    if (app != "rawtherapee" && app != "darktable") {
      reply({}, "app must be rawtherapee or darktable");
      return;
    }
    int idx = tabWidget->currentIndex();
    if (args.contains("photo")) {
      QString err;
      idx = findPhoto(args["photo"], &err);
      if (idx < 0) {
        reply({}, err);
        return;
      }
      tabWidget->setCurrentIndex(idx);
    }
    QString version = args["version"].toString("raw");
    if (version != "raw" && version != "processed") {
      reply({}, "version must be raw or processed");
      return;
    }
    QString path;
    QString err = sendToEditor(idx, app, &path, version == "processed");
    if (!err.isEmpty()) {
      reply({}, err);
      return;
    }
    lblStatus->setText(QString("Sent %1 to %2")
                           .arg(QFileInfo(path).fileName(), app));
    lblStatus->setStyleSheet("color: green; font-weight: bold;");
    reply({{"photo", tabWidget->tabText(idx)},
           {"file", path},
           {"app", app},
           {"version", version}},
          "");

  } else {
    reply({}, "unknown command '" + cmd +
                  "'; available: ping, get_status, get_settings, "
                  "set_settings, detect_scanner, scan, list_photos, "
                  "get_photo, adjust_photo, close_photo, save_photos, "
                  "open_in_editor");
  }
}
