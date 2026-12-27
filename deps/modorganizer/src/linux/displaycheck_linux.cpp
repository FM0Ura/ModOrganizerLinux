#include "displaycheck_linux.h"

#include <QByteArray>
#include <QFile>
#include <QRegularExpression>

#include <cerrno>
#include <cstddef>
#include <cstring>

#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace
{
// whether a server may be listening at the address; false only for the errors that mean
// there is none, or that this user can't use it. Doesn't block
bool mayConnect(const sockaddr* address, socklen_t size)
{
  const int fd =
      ::socket(address->sa_family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
  if (fd < 0) {
    return errno != EAFNOSUPPORT;
  }

  int error = ::connect(fd, address, size) == 0 ? 0 : errno;

  if (error == EINPROGRESS) {
    // TCP, only used with the loopback: the answer is immediate, except with a firewall
    pollfd p{fd, POLLOUT, 0};
    socklen_t length = sizeof(error);
    if (::poll(&p, 1, 200) != 1 ||
        ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &length) != 0) {
      error = 0;
    }
  }

  ::close(fd);

  switch (error) {
  case ENOENT:
  case ENOTDIR:
  case EACCES:
  case ECONNREFUSED:
  case EADDRNOTAVAIL:
  case ENETUNREACH:
    return false;
  default:
    return true;
  }
}

// a socket file, or an abstract socket if `name` starts with a null byte
bool mayConnectUnix(const QByteArray& name)
{
  sockaddr_un address{};
  if (name.size() >= qsizetype(sizeof(address.sun_path))) {
    return true;
  }

  address.sun_family = AF_UNIX;
  std::memcpy(address.sun_path, name.constData(), name.size());

  // the null byte at the end counts for a file, but would be part of an abstract name
  const bool abstract = name.startsWith('\0');
  return mayConnect(reinterpret_cast<const sockaddr*>(&address),
                    offsetof(sockaddr_un, sun_path) + name.size() + (abstract ? 0 : 1));
}

bool mayConnectLoopback(quint16 port)
{
  sockaddr_in v4{};
  v4.sin_family      = AF_INET;
  v4.sin_port        = htons(port);
  v4.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

  sockaddr_in6 v6{};
  v6.sin6_family = AF_INET6;
  v6.sin6_port   = htons(port);
  v6.sin6_addr   = in6addr_loopback;

  return mayConnect(reinterpret_cast<const sockaddr*>(&v4), sizeof(v4)) ||
         mayConnect(reinterpret_cast<const sockaddr*>(&v6), sizeof(v6));
}

// the same socket as wl_display_connect()
bool mayReachWayland(const QProcessEnvironment& env)
{
  if (env.contains("WAYLAND_SOCKET")) {
    // a connection that is already open
    return true;
  }

  const auto name = env.value("WAYLAND_DISPLAY", "wayland-0");
  if (name.startsWith('/')) {
    return mayConnectUnix(QFile::encodeName(name));
  }

  const auto dir = env.value("XDG_RUNTIME_DIR");
  return !name.isEmpty() && dir.startsWith('/') &&
         mayConnectUnix(QFile::encodeName(dir + "/" + name));
}

// the forms of DISPLAY that xcb_connect() accepts
bool mayReachX11(const QString& display)
{
  // <path of the socket>[.<screen>], also after "unix:"
  const auto path = display.startsWith("unix:/") ? display.mid(5) : display;
  if (path.startsWith('/')) {
    static const QRegularExpression screen("\\.\\d+$");
    return mayConnectUnix(QFile::encodeName(path)) ||
           mayConnectUnix(QFile::encodeName(QString(path).remove(screen)));
  }

  // a local display: the socket file, the abstract socket of the same name or, last,
  // TCP
  static const QRegularExpression local("^(?:unix)?:(\\d{1,4})(?:\\.\\d+)?$");
  if (const auto m = local.match(display); m.hasMatch()) {
    const int number = m.captured(1).toInt();
    const auto name  = "/tmp/.X11-unix/X" + QByteArray::number(number);
    return mayConnectUnix(name) || mayConnectUnix(QByteArray(1, '\0') + name) ||
           mayConnectLoopback(quint16(6000 + number));
  }

  // a remote one, which may take long to answer, or something unknown; without a
  // colon it is not a display
  return display.contains(':');
}

// the Qt platform asked for: the last -platform/--platform argument with a value, else
// QT_QPA_PLATFORM
QString platform(const QStringList& args, const QProcessEnvironment& env)
{
  QString fromArgs;
  for (qsizetype i = 1; i + 1 < args.size(); ++i) {
    if (args[i] == "-platform" || args[i] == "--platform") {
      fromArgs = args[i + 1];
    }
  }

  return (fromArgs.isEmpty() ? env.value("QT_QPA_PLATFORM") : fromArgs).trimmed();
}
}  // namespace

QString missingDisplayMessage(const QStringList& args, const QProcessEnvironment& env)
{
  const auto p = platform(args, env);

  const auto wayland = env.value("WAYLAND_DISPLAY");
  const auto x11     = env.value("DISPLAY");

  // Qt tries the platforms of the list until one works; with none chosen, it tries
  // wayland in a Wayland session, then xcb
  bool useWayland = false;
  bool useX11     = false;
  if (p.isEmpty()) {
    useWayland = env.contains("WAYLAND_DISPLAY") || env.contains("WAYLAND_SOCKET") ||
                 env.value("XDG_SESSION_TYPE") == "wayland";
    useX11     = true;
  } else {
    for (const auto& name : p.split(';', Qt::SkipEmptyParts)) {
      if (name.startsWith("wayland", Qt::CaseInsensitive)) {
        useWayland = true;
      } else if (name.startsWith("xcb", Qt::CaseInsensitive)) {
        useX11 = true;
      } else {
        return {};
      }
    }
  }

  if (useWayland && mayReachWayland(env)) {
    return {};
  }

  // the xcb platform takes a display from the command line too
  if (useX11 &&
      (args.contains("-display") || args.contains("--display") || mayReachX11(x11))) {
    return {};
  }

  const QString hint =
      "Run it from the desktop, or set WAYLAND_DISPLAY, XDG_RUNTIME_DIR, DISPLAY and "
      "XAUTHORITY to those of the desktop session.";

  if (wayland.isEmpty() && x11.isEmpty()) {
    return "Mod Organizer needs a graphical session, but neither WAYLAND_DISPLAY nor "
           "DISPLAY is set. " +
           hint;
  }

  QStringList tried;
  if (useWayland) {
    tried.push_back(wayland.isEmpty() ? "WAYLAND_DISPLAY is not set"
                                      : "WAYLAND_DISPLAY=" + wayland);
  }
  if (useX11) {
    tried.push_back(x11.isEmpty() ? "DISPLAY is not set" : "DISPLAY=" + x11);
  }

  return "Mod Organizer needs a graphical session, but its display server can't be "
         "reached (" +
         tried.join(", ") + "). " + hint;
}
