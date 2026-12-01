#include "remote_control.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <unistd.h>

namespace {
// Una petición nunca debería pasar de esto (son órdenes, no imágenes)
const int kMaxLineBytes = 1 << 20;
} // namespace

RemoteControl::RemoteControl(Handler handler, QObject *parent)
    : QObject(parent), m_handler(handler), m_server(new QLocalServer(this)) {
  connect(m_server, &QLocalServer::newConnection, this,
          &RemoteControl::onNewConnection);
}

QString RemoteControl::defaultSocketPath() {
  QString env = qEnvironmentVariable("VISOR_V600_SOCKET");
  if (!env.isEmpty())
    return env;
  QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
  if (!runtime.isEmpty() && QDir(runtime).exists())
    return QDir(runtime).filePath("visor_v600.sock");
  return QString("/tmp/visor_v600-%1.sock").arg(getuid());
}

bool RemoteControl::start(QString *error) {
  m_path = defaultSocketPath();

  // ¿Hay otra instancia escuchando? Entonces no le quitamos el socket.
  {
    QLocalSocket probe;
    probe.connectToServer(m_path);
    if (probe.waitForConnected(300)) {
      probe.disconnectFromServer();
      if (error)
        *error = "another instance of the application is already listening "
                 "on " + m_path;
      return false;
    }
  }
  // Socket huérfano de una ejecución anterior
  QLocalServer::removeServer(m_path);

  m_server->setSocketOptions(QLocalServer::UserAccessOption);
  if (!m_server->listen(m_path)) {
    if (error)
      *error = m_server->errorString();
    return false;
  }
  return true;
}

void RemoteControl::onNewConnection() {
  while (QLocalSocket *s = m_server->nextPendingConnection()) {
    connect(s, &QLocalSocket::readyRead, this, [this, s]() { onReadyRead(s); });
    connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
  }
}

void RemoteControl::onReadyRead(QLocalSocket *socket) {
  while (socket->canReadLine()) {
    QByteArray line = socket->readLine().trimmed();
    if (!line.isEmpty())
      dispatch(socket, line);
  }
  if (socket->bytesAvailable() > kMaxLineBytes) {
    socket->write("{\"ok\":false,\"error\":\"request too long\"}\n");
    socket->disconnectFromServer();
  }
}

void RemoteControl::dispatch(QLocalSocket *socket, const QByteArray &line) {
  QJsonParseError perr;
  QJsonDocument doc = QJsonDocument::fromJson(line, &perr);
  QJsonObject req = doc.object();
  QJsonValue id = req.value("id");

  // La respuesta puede llegar mucho después (un escaneo): el socket puede
  // haberse cerrado para entonces
  QPointer<QLocalSocket> sock(socket);
  Reply reply = [sock, id](const QJsonObject &result, const QString &error) {
    if (!sock || sock->state() != QLocalSocket::ConnectedState)
      return;
    QJsonObject resp;
    resp["id"] = id;
    resp["ok"] = error.isEmpty();
    if (error.isEmpty())
      resp["result"] = result;
    else
      resp["error"] = error;
    sock->write(QJsonDocument(resp).toJson(QJsonDocument::Compact) + "\n");
    sock->flush();
  };

  if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
    reply({}, "invalid JSON request: " + perr.errorString());
    return;
  }
  QString cmd = req.value("cmd").toString();
  if (cmd.isEmpty()) {
    reply({}, "missing 'cmd'");
    return;
  }
  m_handler(cmd, req.value("args").toObject(), reply);
}
