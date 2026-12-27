// the display check of main() on Linux: QApplication aborts without a display, so the
// missing display is reported before it is created

#include <gtest/gtest.h>

#include <QByteArray>
#include <QFile>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>
#include <QTemporaryDir>

#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <string>
#include <utility>

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "linux/displaycheck_linux.h"

namespace
{
QProcessEnvironment environment(std::initializer_list<std::pair<QString, QString>> vars)
{
  QProcessEnvironment env;
  for (const auto& [name, value] : vars) {
    env.insert(name, value);
  }
  return env;
}

const QStringList NoArgs{"ModOrganizer"};

// a listening Unix socket; a name that starts with a null byte is abstract. The file
// stays when it is closed, as the one of a server that crashed
class Listener
{
public:
  explicit Listener(const QByteArray& name)
  {
    sockaddr_un address{};
    if (name.size() >= qsizetype(sizeof(address.sun_path))) {
      return;
    }
    address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, name.constData(), name.size());

    m_fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    m_ok = ::bind(m_fd, reinterpret_cast<const sockaddr*>(&address),
                  offsetof(sockaddr_un, sun_path) + name.size()) == 0 &&
           ::listen(m_fd, 4) == 0;
  }

  ~Listener() { close(); }

  Listener(const Listener&)            = delete;
  Listener& operator=(const Listener&) = delete;

  bool ok() const { return m_ok; }

  void close()
  {
    if (m_fd >= 0) {
      ::close(m_fd);
      m_fd = -1;
    }
  }

private:
  int m_fd  = -1;
  bool m_ok = false;
};

// a display number without a server
const QString DeadDisplay = ":4242";

// the abstract socket of a display, so that the tests leave no file in /tmp/.X11-unix
QByteArray abstractX11(int display)
{
  return QByteArray(1, '\0') + "/tmp/.X11-unix/X" + QByteArray::number(display);
}

std::string check(std::initializer_list<std::pair<QString, QString>> vars,
                  const QStringList& args = NoArgs)
{
  return missingDisplayMessage(args, environment(vars)).toStdString();
}
}  // namespace

TEST(DisplayCheck, NoDisplayIsReported)
{
  const auto message = missingDisplayMessage(NoArgs, environment({}));
  EXPECT_TRUE(message.startsWith("Mod Organizer needs a graphical session"))
      << message.toStdString();
  EXPECT_TRUE(message.contains("XAUTHORITY")) << message.toStdString();
}

TEST(DisplayCheck, WaylandOrX11DisplayIsEnough)
{
  QTemporaryDir dir;
  const QString path = dir.filePath("wayland-7");
  const int number   = 3000 + ::getpid() % 1000;
  Listener wayland(QFile::encodeName(path));
  Listener x11(abstractX11(number));
  ASSERT_TRUE(wayland.ok() && x11.ok());

  const QString live = QString(":%1").arg(number);

  EXPECT_EQ("",
            check({{"WAYLAND_DISPLAY", "wayland-7"}, {"XDG_RUNTIME_DIR", dir.path()}}));
  EXPECT_EQ("", check({{"WAYLAND_DISPLAY", path}}));
  EXPECT_EQ("", check({{"DISPLAY", live}}));
  EXPECT_EQ("", check({{"DISPLAY", live + ".0"}}));
  EXPECT_EQ("", check({{"DISPLAY", "unix" + live}}));

  // Qt tries both, so one of them is enough
  EXPECT_EQ("", check({{"WAYLAND_DISPLAY", path}, {"DISPLAY", DeadDisplay}}));
  EXPECT_EQ("", check({{"WAYLAND_DISPLAY", path + "-gone"}, {"DISPLAY", live}}));
}

TEST(DisplayCheck, UnreachableDisplaysAreReported)
{
  QTemporaryDir dir;

  const auto x11 = check({{"DISPLAY", DeadDisplay}});
  EXPECT_NE(std::string::npos, x11.find("(DISPLAY=:4242)")) << x11;

  const auto both = check({{"DISPLAY", DeadDisplay},
                           {"WAYLAND_DISPLAY", "wayland-7"},
                           {"XDG_RUNTIME_DIR", dir.path()}});
  EXPECT_NE(std::string::npos, both.find("(WAYLAND_DISPLAY=wayland-7, DISPLAY=:4242)"))
      << both;

  // the socket file of a server that is gone
  Listener crashed(QFile::encodeName(dir.filePath("wayland-7")));
  ASSERT_TRUE(crashed.ok());
  crashed.close();
  ASSERT_TRUE(QFile::exists(dir.filePath("wayland-7")));
  EXPECT_NE("",
            check({{"WAYLAND_DISPLAY", "wayland-7"}, {"XDG_RUNTIME_DIR", dir.path()}}));

  // a relative name needs XDG_RUNTIME_DIR
  EXPECT_NE("", check({{"WAYLAND_DISPLAY", "wayland-7"}}));
}

TEST(DisplayCheck, DisplaysThatCantBeCheckedPass)
{
  for (const char* display : {"example.invalid:0", "localhost:10.0", "192.0.2.1:0",
                              "tcp/example.invalid:0", "[::1]:3"}) {
    EXPECT_EQ("", check({{"DISPLAY", display}})) << display;
  }

  // a connection inherited from the parent process
  EXPECT_EQ("", check({{"WAYLAND_SOCKET", "5"}}));

  // the xcb platform takes the display from this argument
  EXPECT_EQ("", check({{"DISPLAY", DeadDisplay}},
                      {"ModOrganizer", "-display", "example.invalid:0"}));
}

TEST(DisplayCheck, DisplayMayBeTheSocketPath)
{
  QTemporaryDir dir;
  const QString path = dir.filePath("x:0");
  Listener x11(QFile::encodeName(path));
  ASSERT_TRUE(x11.ok());

  EXPECT_EQ("", check({{"DISPLAY", path}}));
  EXPECT_EQ("", check({{"DISPLAY", path + ".1"}}));
  EXPECT_EQ("", check({{"DISPLAY", "unix:" + path}}));
  EXPECT_NE("", check({{"DISPLAY", dir.filePath("gone:0")}}));
}

TEST(DisplayCheck, OnlyTheDisplayOfTheChosenPlatformCounts)
{
  QTemporaryDir dir;
  Listener wayland(QFile::encodeName(dir.filePath("wayland-0")));
  ASSERT_TRUE(wayland.ok());

  const auto run = [&](const char* platform, const char* display) {
    return check({{"QT_QPA_PLATFORM", platform},
                  {"WAYLAND_DISPLAY", display},
                  {"XDG_RUNTIME_DIR", dir.path()},
                  {"DISPLAY", DeadDisplay}});
  };

  EXPECT_NE("", run("xcb", "wayland-0"));
  EXPECT_EQ("", run("wayland", "wayland-0"));
  EXPECT_EQ("", run("xcb;wayland", "wayland-0"));
  EXPECT_NE("", run("wayland", "gone"));
  EXPECT_NE("", run("xcb:arg;wayland", "gone"));

  // a platform without a display in the list
  EXPECT_EQ("", run("wayland;offscreen", "gone"));

  // libwayland uses wayland-0 without WAYLAND_DISPLAY; Qt tries it in a Wayland session
  EXPECT_EQ("",
            check({{"XDG_SESSION_TYPE", "wayland"}, {"XDG_RUNTIME_DIR", dir.path()}}));
  EXPECT_NE("", check({{"XDG_RUNTIME_DIR", dir.path()}}));
}

TEST(DisplayCheck, EmptyVariablesAreNoDisplay)
{
  EXPECT_FALSE(missingDisplayMessage(
                   NoArgs, environment({{"WAYLAND_DISPLAY", ""}, {"DISPLAY", ""}}))
                   .isEmpty());
}

TEST(DisplayCheck, PlatformsWithoutADisplayPass)
{
  for (const char* platform : {"offscreen", "minimal", "vnc"}) {
    EXPECT_TRUE(
        missingDisplayMessage(NoArgs, environment({{"QT_QPA_PLATFORM", platform}}))
            .isEmpty())
        << platform;
  }
}

TEST(DisplayCheck, WaylandAndXcbPlatformsNeedADisplay)
{
  for (const char* platform : {"wayland", "xcb", "wayland;xcb", "wayland-egl"}) {
    EXPECT_FALSE(
        missingDisplayMessage(NoArgs, environment({{"QT_QPA_PLATFORM", platform}}))
            .isEmpty())
        << platform;
  }
}

TEST(DisplayCheck, PlatformArgumentWinsOverTheVariable)
{
  EXPECT_TRUE(missingDisplayMessage({"ModOrganizer", "-platform", "offscreen"},
                                    environment({{"QT_QPA_PLATFORM", "xcb"}}))
                  .isEmpty());
  EXPECT_TRUE(missingDisplayMessage({"ModOrganizer", "--platform", "offscreen"},
                                    environment({}))
                  .isEmpty());
  EXPECT_FALSE(missingDisplayMessage({"ModOrganizer", "-platform", "xcb"},
                                     environment({{"QT_QPA_PLATFORM", "offscreen"}}))
                   .isEmpty());
}

TEST(DisplayCheck, PlatformArgumentWithoutValueIsIgnored)
{
  EXPECT_TRUE(missingDisplayMessage({"ModOrganizer", "-platform"},
                                    environment({{"QT_QPA_PLATFORM", "offscreen"}}))
                  .isEmpty());
}
