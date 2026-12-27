#include "multiprocess.h"
#include "utility.h"
#include <QFile>
#include <QLocalSocket>
#include <log.h>
#include <report.h>

#ifndef _WIN32
#include "linux/instancefiles_linux.h"
#include <unistd.h>
#endif

static const char s_Key[]  = "mo-43d1a3ad-eeb0-4818-97c9-eda5216c29b5";
static const int s_Timeout = 5000;

using MOBase::reportError;

#ifndef _WIN32
// what to tell the user when files left by another user, such as root, are the likely
// cause of a failure; empty if there are none
static QString foreignFilesMessage()
{
  return instancefiles::foreignFilesMessage(instancefiles::paths(s_Key), ::geteuid());
}
#endif

MOMultiProcess::MOMultiProcess(bool allowMultiple, QObject* parent)
    : QObject(parent), m_Ephemeral(false), m_OwnsSM(false)
{
  m_SharedMem.setKey(s_Key);
#ifndef _WIN32
  // the segment of a crashed or killed process stays on Linux; attaching to it and
  // detaching removes it if no other process uses it
  //
  // a System V key comes from the inode of a file in the temporary directory: when
  // that file is gone, create() makes a new one, whose inode may be the one of a
  // stale segment's file (ext4 reuses freed inodes), so create() fails with
  // AlreadyExists, removes its file again and attach() then fails; making the file
  // first lets attach() find such a segment and detach() remove it
  if (m_SharedMem.nativeIpcKey().type() == QNativeIpcKey::Type::SystemV) {
    QFile keyFile(m_SharedMem.nativeKey());
    if (!keyFile.exists() && !keyFile.open(QIODevice::WriteOnly)) {
      MOBase::log::warn("cannot create {}: {}", keyFile.fileName(),
                        keyFile.errorString());
    }
  }
  if (m_SharedMem.attach())
    m_SharedMem.detach();
#endif

  if (!m_SharedMem.create(1)) {
    if (m_SharedMem.error() == QSharedMemory::AlreadyExists) {
      if (!allowMultiple) {
        m_SharedMem.attach();
        m_Ephemeral = true;
      }
    }

    if ((m_SharedMem.error() != QSharedMemory::NoError) &&
        (m_SharedMem.error() != QSharedMemory::AlreadyExists)) {
#ifndef _WIN32
      if (const auto why = foreignFilesMessage(); !why.isEmpty()) {
        MOBase::log::error("SHM error: {}", m_SharedMem.errorString());
        throw MOBase::MyException(why);
      }
#endif
      throw MOBase::MyException(tr("SHM error: %1").arg(m_SharedMem.errorString()));
    }
  } else {
    m_OwnsSM = true;
  }

  if (m_OwnsSM) {
    connect(&m_Server, SIGNAL(newConnection()), this, SLOT(receiveMessage()),
            Qt::QueuedConnection);
    // has to be called before listen
    m_Server.setSocketOptions(QLocalServer::WorldAccessOption);
#ifndef _WIN32
    QLocalServer::removeServer(s_Key);  // socket file left by a crashed primary
#endif
    if (!m_Server.listen(s_Key)) {
#ifndef _WIN32
      // not fatal, but links and shortcuts opened from now on don't reach this process
      MOBase::log::error("cannot listen for other processes: {}\n{}",
                         m_Server.errorString(), foreignFilesMessage());
#endif
    }
  }
}

void MOMultiProcess::sendMessage(const QString& message)
{
  if (m_OwnsSM) {
    // nobody there to receive the message
    return;
  }
  QLocalSocket socket(this);

  bool connected = false;
  for (int i = 0; i < 2 && !connected; ++i) {
    if (i > 0) {
      Sleep(250);
    }

    // other process may be just starting up
    socket.connectToServer(s_Key, QIODevice::WriteOnly);
    connected = socket.waitForConnected(s_Timeout);
  }

  if (!connected) {
#ifndef _WIN32
    if (const auto why = foreignFilesMessage(); !why.isEmpty()) {
      MOBase::log::error("failed to connect to running process: {}",
                         socket.errorString());
      reportError(why);
      return;
    }
#endif
    reportError(
        tr("failed to connect to running process: %1").arg(socket.errorString()));
    return;
  }

  socket.write(message.toUtf8());
  if (!socket.waitForBytesWritten(s_Timeout)) {
    if (socket.bytesToWrite()) {
      reportError(tr("failed to communicate with running process: %1")
                      .arg(socket.errorString()));
    }
  }

  socket.disconnectFromServer();
  socket.waitForDisconnected();
}

void MOMultiProcess::receiveMessage()
{
  QLocalSocket* socket = m_Server.nextPendingConnection();
  if (!socket) {
    return;
  }

  if (!socket->waitForReadyRead(s_Timeout)) {
    // check if there are bytes available; if so, it probably means the data was
    // already received by the time waitForReadyRead() was called and the
    // connection has been closed
    const auto av = socket->bytesAvailable();

    if (av <= 0) {
      MOBase::log::error("failed to receive data from secondary process: {}",
                         socket->errorString());

      reportError(tr("failed to receive data from secondary process: %1")
                      .arg(socket->errorString()));
      return;
    }
  }

  QString message = QString::fromUtf8(socket->readAll().constData());
  emit messageSent(message);
  socket->disconnectFromServer();
}
