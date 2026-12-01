#ifndef REMOTE_CONTROL_H
#define REMOTE_CONTROL_H

// Control remoto de la aplicación abierta (lo usa el servidor MCP).
//
// Escucha en un socket Unix local (solo accesible para el usuario):
//   $VISOR_V600_SOCKET, o $XDG_RUNTIME_DIR/visor_v600.sock, o
//   /tmp/visor_v600-<uid>.sock
// Protocolo: una petición JSON por línea
//   {"id": 1, "cmd": "list_photos", "args": {...}}
// y una respuesta JSON por línea, con el mismo id:
//   {"id": 1, "ok": true, "result": {...}}  /  {"id": 1, "ok": false, "error": "..."}
// Las órdenes largas (escanear) responden al terminar; mientras tanto se
// pueden atender otras peticiones.

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <functional>

class QLocalServer;
class QLocalSocket;

class RemoteControl : public QObject {
  Q_OBJECT

public:
  // reply(result, error): error vacío = correcto
  using Reply = std::function<void(const QJsonObject &result,
                                   const QString &error)>;
  using Handler = std::function<void(const QString &cmd,
                                     const QJsonObject &args, Reply reply)>;

  explicit RemoteControl(Handler handler, QObject *parent = nullptr);

  // Empieza a escuchar. Falso (y error) si no se puede o si ya hay otra
  // instancia de la aplicación escuchando en el mismo socket.
  bool start(QString *error);
  QString socketPath() const { return m_path; }

  static QString defaultSocketPath();

private slots:
  void onNewConnection();

private:
  void onReadyRead(QLocalSocket *socket);
  void dispatch(QLocalSocket *socket, const QByteArray &line);

  Handler m_handler;
  QLocalServer *m_server;
  QString m_path;
};

#endif
