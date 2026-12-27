#include "../src/linux/appimage_linux.h"
#include "../src/linux/nxmhandler_linux.h"
#include "../src/modllink.h"
#include "tempdir.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QFile>
#include <QTimer>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <stdexcept>
#include <tuple>

namespace fs = std::filesystem;
using nxmhandler::Action;
using nxmhandler::Environment;

namespace
{
// sets (or, with nullptr, unsets) an environment variable for the lifetime of the
// object
struct ScopedEnv
{
  ScopedEnv(const char* name, const char* value)
      : m_name(name), m_had(qEnvironmentVariableIsSet(name)), m_old(qgetenv(name))
  {
    if (value) {
      qputenv(name, value);
    } else {
      qunsetenv(name);
    }
  }
  ~ScopedEnv()
  {
    if (m_had) {
      qputenv(m_name, m_old);
    } else {
      qunsetenv(m_name);
    }
  }
  const char* m_name;
  bool m_had;
  QByteArray m_old;
};

Environment direct(const QString& exe)
{
  Environment e;
  e.executable = exe;
  return e;
}
}  // namespace

TEST(NxmHandler, QuoteExecArgument)
{
  using nxmhandler::quoteExecArgument;
  EXPECT_EQ(quoteExecArgument("/opt/mo2/bin/ModOrganizer"),
            "/opt/mo2/bin/ModOrganizer");
  EXPECT_EQ(quoteExecArgument("/home/u/Mod Organizer/ModOrganizer"),
            "\"/home/u/Mod Organizer/ModOrganizer\"");
  EXPECT_EQ(quoteExecArgument("/x/a$b\"c\\d`e"), "\"/x/a\\$b\\\"c\\\\d\\`e\"");
  EXPECT_EQ(quoteExecArgument("/x/100%"), "/x/100%%");
  EXPECT_EQ(quoteExecArgument("/x/Módulos/ModOrganizer"), "/x/Módulos/ModOrganizer");
  EXPECT_EQ(quoteExecArgument(""), "\"\"");
}

TEST(NxmHandler, LauncherDirect)
{
  EXPECT_EQ(nxmhandler::launcher(direct("/opt/mo2/bin/ModOrganizer")),
            QStringList{"/opt/mo2/bin/ModOrganizer"});
}

TEST(NxmHandler, LauncherDistrobox)
{
  Environment e = direct("/home/u/Mod Organizer/bin/ModOrganizer");
  e.inContainer = true;
  e.containerId = "mo2-run";
  EXPECT_EQ(nxmhandler::launcher(e),
            (QStringList{"distrobox", "enter", "mo2-run", "--",
                         "/home/u/Mod Organizer/bin/ModOrganizer"}));
}

TEST(NxmHandler, LauncherAppImageWins)
{
  Environment e = direct("/tmp/.mount_x/usr/bin/ModOrganizer");
  e.inContainer = true;
  e.containerId = "mo2-run";
  e.appImage    = "/home/u/Apps/ModOrganizer.AppImage";
  EXPECT_EQ(nxmhandler::launcher(e), QStringList{"/home/u/Apps/ModOrganizer.AppImage"});
}

TEST(NxmHandler, ContainerWithoutIdIsRefused)
{
  Environment e = direct("/opt/mo2/bin/ModOrganizer");
  e.inContainer = true;
  EXPECT_THROW(nxmhandler::launcher(e), std::runtime_error);
  EXPECT_THROW(nxmhandler::desktopFileContent(e), std::runtime_error);
}

TEST(NxmHandler, DesktopFileContent)
{
  Environment e = direct("/home/u/Mod Organizer/bin/ModOrganizer");
  e.inContainer = true;
  e.containerId = "mo2-run";

  EXPECT_EQ(
      nxmhandler::desktopFileContent(e),
      "[Desktop Entry]\n"
      "Type=Application\n"
      "Name=Mod Organizer 2 (nxm links)\n"
      "Comment=Download Nexus Mods links with Mod Organizer 2\n"
      "Exec=distrobox enter mo2-run -- \"/home/u/Mod Organizer/bin/ModOrganizer\" "
      "%u\n"
      "Terminal=false\n"
      "NoDisplay=true\n"
      "MimeType=x-scheme-handler/nxm;\n"
      "X-ModOrganizer-Version=\n");
}

// the AppImage path, with spaces and non-ASCII characters, is one quoted argument
TEST(NxmHandler, DesktopFileQuotesAppImageWithSpaces)
{
  Environment e;
  e.appImage =
      QString::fromUtf8("/home/u/Applications/Mod Organizer \xc3\xa7.AppImage");

  EXPECT_EQ(nxmhandler::desktopFileContent(e),
            QString::fromUtf8(
                "[Desktop Entry]\n"
                "Type=Application\n"
                "Name=Mod Organizer 2 (nxm links)\n"
                "Comment=Download Nexus Mods links with Mod Organizer 2\n"
                "Exec=\"/home/u/Applications/Mod Organizer \xc3\xa7.AppImage\" %u\n"
                "Terminal=false\n"
                "NoDisplay=true\n"
                "MimeType=x-scheme-handler/nxm;\n"
                "X-ModOrganizer-Version=\n"));
}

// the string escapes of the Desktop Entry Specification apply on top of the quoting of
// Exec: a backslash of the quoted argument is written twice
TEST(NxmHandler, DesktopFileEscapesBackslashes)
{
  const auto content = nxmhandler::desktopFileContent(direct("/x/a$b/ModOrganizer"));
  EXPECT_TRUE(content.contains("\nExec=\"/x/a\\\\$b/ModOrganizer\" %u\n"))
      << content.toStdString();
}

TEST(NxmHandler, Decide)
{
  using nxmhandler::decide;
  EXPECT_EQ(decide("", false), Action::WriteFileAndSetDefault);
  EXPECT_EQ(decide("  \n", false), Action::WriteFileAndSetDefault);
  EXPECT_EQ(decide("org.modorganizer.ModOrganizer2.nxm.desktop", false),
            Action::WriteFile);
  EXPECT_EQ(decide(" org.modorganizer.ModOrganizer2.nxm.desktop\n", false),
            Action::WriteFile);
  EXPECT_EQ(decide("vortex-nxm.desktop", false), Action::None);
  // the file of the Wine installer of Mod Organizer 2 is another handler, not ours
  EXPECT_EQ(decide("modorganizer2-nxm-handler.desktop", false), Action::None);

  EXPECT_EQ(decide("", true), Action::WriteFileAndSetDefault);
  EXPECT_EQ(decide("org.modorganizer.ModOrganizer2.nxm.desktop", true),
            Action::WriteFileAndSetDefault);
  EXPECT_EQ(decide("vortex-nxm.desktop", true), Action::WriteFileAndSetDefault);
  EXPECT_EQ(decide("modorganizer2-nxm-handler.desktop", true),
            Action::WriteFileAndSetDefault);
}

TEST(NxmHandler, Paths)
{
  TempDir data;
  ScopedEnv xdg("XDG_DATA_HOME", data.path().c_str());
  const auto dir = QString::fromStdString(data.path().string()) + "/applications";
  EXPECT_EQ(nxmhandler::applicationsDir(), dir);
  EXPECT_EQ(nxmhandler::desktopFilePath(),
            dir + "/org.modorganizer.ModOrganizer2.nxm.desktop");
}

TEST(NxmHandler, CommandsDirect)
{
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");

  auto c = nxmhandler::queryCommand();
  EXPECT_EQ(c.program, "xdg-mime");
  EXPECT_EQ(c.arguments, (QStringList{"query", "default", "x-scheme-handler/nxm"}));

  c = nxmhandler::setDefaultCommand();
  EXPECT_EQ(c.program, "xdg-mime");
  EXPECT_EQ(c.arguments,
            (QStringList{"default", "org.modorganizer.ModOrganizer2.nxm.desktop",
                         "x-scheme-handler/nxm"}));

  c = nxmhandler::updateDatabaseCommand("/home/u/.local/share/applications");
  EXPECT_EQ(c.program, "update-desktop-database");
  EXPECT_EQ(c.arguments, QStringList{"/home/u/.local/share/applications"});
}

TEST(NxmHandler, CommandsHost)
{
  TempDir bin;
  const auto hostExec = bin.path() / "distrobox-host-exec";
  {
    std::ofstream(hostExec) << "#!/bin/sh\nexec \"$@\"\n";
  }
  fs::permissions(hostExec, fs::perms::owner_all);

  ScopedEnv bridge("MO2_VFS_BRIDGE", "host");
  ScopedEnv path("PATH", bin.path().c_str());

  const auto c = nxmhandler::queryCommand();
  EXPECT_EQ(c.program, QString::fromStdString(hostExec.string()));
  EXPECT_EQ(c.arguments,
            (QStringList{"xdg-mime", "query", "default", "x-scheme-handler/nxm"}));
}

TEST(NxmHandler, CurrentEnvironment)
{
  ScopedEnv bridge("MO2_VFS_BRIDGE", "host");
  ScopedEnv container("CONTAINER_ID", "box");

  // the AppImage comes from what captureAndRestore() found, not from $APPIMAGE
  appimage::setInfoForTesting({"/a/b.AppImage", "/tmp/.mount_x"});
  const auto e = nxmhandler::currentEnvironment();
  appimage::setInfoForTesting({});
  EXPECT_EQ(e.appImage, "/a/b.AppImage");
  EXPECT_EQ(e.containerId, "box");
  EXPECT_TRUE(e.inContainer);
  EXPECT_FALSE(e.executable.isEmpty());
}

namespace
{
// a fake xdg-mime and update-desktop-database in a directory put first in the PATH:
// they append their arguments to calls.log; `xdg-mime query` prints the content of
// default.txt, `xdg-mime default` writes it
struct FakeTools
{
  TempDir dir;
  fs::path bin, data, log, defaultFile;

  FakeTools()
      : bin(dir.path() / "bin"), data(dir.path() / "data"),
        log(dir.path() / "calls.log"), defaultFile(dir.path() / "default.txt")
  {
    fs::create_directories(bin);
    script("xdg-mime", "echo \"xdg-mime $*\" >> '" + log.string() +
                           "'\n"
                           "case \"$1\" in\n"
                           "  query) cat '" +
                           defaultFile.string() +
                           "' 2>/dev/null; exit 0 ;;\n"
                           "  default) echo \"$2\" > '" +
                           defaultFile.string() +
                           "' ;;\n"
                           "esac\n");
    script("update-desktop-database",
           "echo \"update-desktop-database $*\" >> '" + log.string() + "'\n");
    script("update-mime-database",
           "echo \"update-mime-database $*\" >> '" + log.string() + "'\n");
  }

  void script(const std::string& name, const std::string& body)
  {
    const auto p = bin / name;
    std::ofstream(p) << "#!/bin/sh\n" << body;
    fs::permissions(p, fs::perms::owner_all);
  }

  void setDefault(const std::string& handler)
  {
    std::ofstream(defaultFile) << handler << "\n";
  }

  QString calls() const
  {
    QFile f(QString::fromStdString(log.string()));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
  }

  QString desktopFile() const
  {
    QFile f(QString::fromStdString(
        (data / "applications" / "org.modorganizer.ModOrganizer2.nxm.desktop")
            .string()));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
  }

  std::string pathWithSh() const { return bin.string() + ":/usr/bin:/bin"; }
};

// runs registerHandler() or another function that takes a Done, and its event loop
// until `done` (10 s at most)
std::pair<bool, QString>
waitFor(const std::function<void(nxmhandler::Done)>& registration)
{
  std::optional<std::pair<bool, QString>> r;
  bool synchronous = true;
  QEventLoop loop;

  registration([&](bool ok, const QString& message) {
    r = {ok, message};
    loop.quit();
  });

  // the contract: never called from inside the registration
  synchronous = r.has_value();
  EXPECT_FALSE(synchronous);

  if (!r) {
    QTimer::singleShot(10000, &loop, &QEventLoop::quit);
    loop.exec();
  }

  return r.value_or(std::pair<bool, QString>{false, "timeout"});
}

std::pair<bool, QString> registerAndWait(bool force)
{
  return waitFor([force](nxmhandler::Done done) {
    nxmhandler::registerHandler(force, done);
  });
}
}  // namespace

TEST(NxmHandlerRegistration, NoHandlerWritesTheFileAndSetsTheDefault)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();

  EXPECT_TRUE(t.desktopFile().contains(
      "Exec=" + nxmhandler::quoteExecArgument(QCoreApplication::applicationFilePath())))
      << t.desktopFile().toStdString();
  EXPECT_TRUE(t.calls().contains("xdg-mime query default x-scheme-handler/nxm"));
  EXPECT_TRUE(
      t.calls().contains("xdg-mime default org.modorganizer.ModOrganizer2.nxm.desktop "
                         "x-scheme-handler/nxm"));
  EXPECT_TRUE(t.calls().contains("update-desktop-database "));
}

TEST(NxmHandlerRegistration, OurHandlerOnlyRewritesTheFile)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  t.setDefault("org.modorganizer.ModOrganizer2.nxm.desktop");
  fs::create_directories(t.data / "applications");
  std::ofstream(t.data / "applications" / "org.modorganizer.ModOrganizer2.nxm.desktop")
      << "old\n";

  const auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();

  EXPECT_TRUE(t.desktopFile().startsWith("[Desktop Entry]\n"));
  EXPECT_FALSE(t.calls().contains("xdg-mime default "));
}

TEST(NxmHandlerRegistration, OtherHandlerIsKeptUnlessForced)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  t.setDefault("vortex-nxm.desktop");

  auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_TRUE(t.desktopFile().isEmpty());
  EXPECT_FALSE(t.calls().contains("xdg-mime default "));

  std::tie(ok, message) = registerAndWait(true);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_FALSE(t.desktopFile().isEmpty());
  EXPECT_TRUE(
      t.calls().contains("xdg-mime default org.modorganizer.ModOrganizer2.nxm.desktop "
                         "x-scheme-handler/nxm"));
}

TEST(NxmHandlerRegistration, MissingXdgMimeFails)
{
  TempDir empty, data;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", empty.path().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", data.path().c_str());

  const auto [ok, message] = registerAndWait(false);
  EXPECT_FALSE(ok);
  EXPECT_TRUE(message.contains("xdg-mime")) << message.toStdString();
  EXPECT_FALSE(fs::exists(data.path() / "applications"));
}

TEST(NxmHandlerRegistration, ContainerWithoutIdFails)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "host");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv container("CONTAINER_ID", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto [ok, message] = registerAndWait(true);
  EXPECT_FALSE(ok);
  EXPECT_TRUE(message.contains("CONTAINER_ID")) << message.toStdString();
  EXPECT_TRUE(t.calls().isEmpty());
}

TEST(NxmHandlerRegistration, HostModeGoesThroughDistroboxHostExec)
{
  FakeTools t;
  t.script("distrobox-host-exec",
           "echo \"host $*\" >> '" + t.log.string() + "'\nexec \"$@\"\n");
  ScopedEnv bridge("MO2_VFS_BRIDGE", "host");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv container("CONTAINER_ID", "test-box");
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();

  EXPECT_TRUE(t.calls().contains("host xdg-mime query default x-scheme-handler/nxm"));
  EXPECT_TRUE(t.desktopFile().contains("Exec=distrobox enter test-box -- "))
      << t.desktopFile().toStdString();
}

TEST(NxmHandler, Mo2listDesktopFile)
{
  // an AppImage, a distrobox and a plain executable: the Exec line always ends with %f
  Environment appImage;
  appImage.appImage = "/a/Mod Organizer.AppImage";

  Environment box = direct("/opt/mo2/ModOrganizer");
  box.inContainer = true;
  box.containerId = "mo2-run";

  const Environment plain = direct("/opt/mo2/ModOrganizer");

  for (const auto& e : {appImage, box, plain}) {
    const auto content = nxmhandler::mo2listDesktopFileContent(e);
    EXPECT_TRUE(content.startsWith("[Desktop Entry]\n")) << content.toStdString();
    EXPECT_TRUE(content.contains("MimeType=application/x-mo2list;\n"))
        << content.toStdString();

    QString exec;
    for (const auto& line : content.split('\n')) {
      if (line.startsWith("Exec=")) {
        exec = line;
      }
    }
    EXPECT_TRUE(exec.endsWith(" %f")) << exec.toStdString();
  }

  EXPECT_TRUE(nxmhandler::mo2listDesktopFileContent(appImage).contains(
      "Exec=\"/a/Mod Organizer.AppImage\" %f\n"));
  EXPECT_TRUE(nxmhandler::mo2listDesktopFileContent(box).contains(
      "Exec=distrobox enter mo2-run -- /opt/mo2/ModOrganizer %f\n"));
  EXPECT_TRUE(nxmhandler::mo2listDesktopFileContent(plain).contains(
      "Exec=/opt/mo2/ModOrganizer %f\n"));

  Environment bad = direct("/x");
  bad.inContainer = true;
  EXPECT_THROW(nxmhandler::mo2listDesktopFileContent(bad), std::runtime_error);
}

TEST(NxmHandler, Mo2listMimeXml)
{
  const auto xml = nxmhandler::mo2listMimeXml();
  EXPECT_TRUE(xml.contains("<glob pattern=\"*.mo2list\"/>")) << xml.toStdString();
  EXPECT_TRUE(xml.contains("type=\"application/x-mo2list\""));
}

TEST(NxmHandlerRegistration, Mo2listIsRegisteredWithTheHandler)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto [ok, message] = registerAndWait(true);
  ASSERT_TRUE(ok) << message.toStdString();

  EXPECT_TRUE(fs::exists(t.data / "applications" /
                         "org.modorganizer.ModOrganizer2.mo2list.desktop"));
  QFile xml(QString::fromStdString(
      (t.data / "mime" / "packages" / "org.modorganizer.mo2list.xml").string()));
  ASSERT_TRUE(xml.open(QIODevice::ReadOnly));
  EXPECT_TRUE(QString::fromUtf8(xml.readAll()).contains("*.mo2list"));
  EXPECT_TRUE(t.calls().contains("update-mime-database "));
  EXPECT_EQ(t.calls().count("update-desktop-database "), 1);
  EXPECT_TRUE(t.calls().contains(
      "xdg-mime default org.modorganizer.ModOrganizer2.mo2list.desktop "
      "application/x-mo2list"));
}

// a host without update-mime-database only gets a warning: the nxm handler is done and
// the menu entry is still written
TEST(NxmHandlerRegistration, Mo2listWithoutUpdateMimeDatabaseStillSucceeds)
{
  FakeTools t;
  fs::remove(t.bin / "update-mime-database");
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto [ok, message] = registerAndWait(true);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_TRUE(fs::exists(t.data / "applications" /
                         "org.modorganizer.ModOrganizer2.mo2list.desktop"));
}

TEST(NxmHandler, DesktopFileHasVersionKey)
{
  Environment e = direct("/opt/mo2/ModOrganizer");
  e.version     = "2.5.2.5";
  EXPECT_TRUE(
      nxmhandler::desktopFileContent(e).contains("\nX-ModOrganizer-Version=2.5.2.5\n"));
  EXPECT_TRUE(nxmhandler::mo2listDesktopFileContent(e).contains(
      "\nX-ModOrganizer-Version=2.5.2.5\n"));
}

TEST(NxmHandler, DesktopFileVersionAndProgramRoundTrip)
{
  Environment e;
  e.appImage = "/home/u/Meus Jogos/MO2 \"x\" $a\\b.AppImage";
  e.version  = "2.5.2.5";

  for (const auto& content :
       {nxmhandler::desktopFileContent(e), nxmhandler::mo2listDesktopFileContent(e)}) {
    EXPECT_EQ(nxmhandler::desktopFileProgram(content), e.appImage)
        << content.toStdString();
    EXPECT_EQ(nxmhandler::desktopFileVersion(content), e.version);
  }

  // in a distrobox, the program is distrobox
  Environment box = direct("/opt/mo2/ModOrganizer");
  box.inContainer = true;
  box.containerId = "mo2-run";
  EXPECT_EQ(nxmhandler::desktopFileProgram(nxmhandler::desktopFileContent(box)),
            "distrobox");
  // distrobox is on the host: what must exist is the executable after `--`
  EXPECT_EQ(nxmhandler::desktopFileTarget(nxmhandler::desktopFileContent(box)),
            "/opt/mo2/ModOrganizer");
  EXPECT_EQ(nxmhandler::desktopFileTarget(nxmhandler::desktopFileContent(e)),
            e.appImage);
}

TEST(NxmHandler, DesktopFileArguments)
{
  using nxmhandler::desktopFileArguments;
  using nxmhandler::desktopFileTarget;
  EXPECT_EQ(desktopFileArguments(
                "[Desktop Entry]\nExec=distrobox enter box -- \"/a b/MO2\" %u\n"),
            (QStringList{"distrobox", "enter", "box", "--", "/a b/MO2", "%u"}));
  EXPECT_EQ(desktopFileTarget(
                "[Desktop Entry]\nExec=distrobox enter box -- \"/a b/MO2\" %u\n"),
            "/a b/MO2");
  EXPECT_EQ(desktopFileTarget(
                "[Desktop Entry]\nExec=/usr/bin/distrobox enter box -- /opt/MO2 %u\n"),
            "/opt/MO2");
  // a distrobox line without an executable has nothing that exists
  EXPECT_EQ(desktopFileTarget("[Desktop Entry]\nExec=distrobox enter box\n"), "");
  EXPECT_EQ(desktopFileArguments("[Desktop Entry]\nName=x\n"), QStringList{});
}

TEST(NxmHandler, DesktopFileProgramQuotedWithSpaces)
{
  using nxmhandler::desktopFileProgram;
  EXPECT_EQ(desktopFileProgram("[Desktop Entry]\nExec=\"/a b/MO2.AppImage\" %u\n"),
            "/a b/MO2.AppImage");
  EXPECT_EQ(desktopFileProgram("[Desktop Entry]\nExec=/x/100%%/MO2 %u\n"),
            "/x/100%/MO2");
  EXPECT_EQ(desktopFileProgram("[Desktop Entry]\nName=x\n"), "");
  EXPECT_EQ(desktopFileProgram(""), "");
  // only the [Desktop Entry] group counts
  EXPECT_EQ(
      desktopFileProgram("[Desktop Entry]\nName=x\n[Desktop Action a]\nExec=/y\n"), "");
}

TEST(NxmHandler, ShouldRewrite)
{
  using nxmhandler::shouldRewrite;
  const QString head = "[Desktop Entry]\nExec=/a/MO2.AppImage %u\n";

  EXPECT_TRUE(shouldRewrite("", true, "2.5.2.5"));
  EXPECT_TRUE(
      shouldRewrite(head + "X-ModOrganizer-Version=2.5.2.5\n", false, "2.5.2.5"));
  // ShouldRewriteWithoutVersionKey: written by 2.5.2.4 or before
  EXPECT_TRUE(shouldRewrite(head, true, "2.5.2.5"));
  EXPECT_TRUE(
      shouldRewrite(head + "X-ModOrganizer-Version=2.5.2.4\n", true, "2.5.2.5"));
  EXPECT_FALSE(
      shouldRewrite(head + "X-ModOrganizer-Version=2.5.2.5\n", true, "2.5.2.5"));
  EXPECT_FALSE(
      shouldRewrite(head + "X-ModOrganizer-Version=2.5.2.6\n", true, "2.5.2.5"));
  // a release candidate is older than the release
  EXPECT_TRUE(
      shouldRewrite(head + "X-ModOrganizer-Version=2.5.2.5rc1\n", true, "2.5.2.5"));
}

TEST(NxmHandler, ShouldRewriteWithUnparsableVersion)
{
  const QString head = "[Desktop Entry]\nExec=/a/MO2.AppImage %u\n";
  bool r             = false;
  EXPECT_NO_THROW(r = nxmhandler::shouldRewrite(head + "X-ModOrganizer-Version=lixo\n",
                                                true, "2.5.2.5"));
  EXPECT_TRUE(r);
}

TEST(NxmHandler, ProgramExists)
{
  TempDir d;
  const auto file = d.path() / "MO2.AppImage";
  std::ofstream(file) << "x";

  EXPECT_TRUE(nxmhandler::programExists(QString::fromStdString(file.string())));
  EXPECT_FALSE(nxmhandler::programExists("/nao/existe"));
  EXPECT_TRUE(nxmhandler::programExists("sh"));
  EXPECT_FALSE(nxmhandler::programExists(""));
}

namespace
{
QString readFile(const fs::path& p)
{
  QFile f(QString::fromStdString(p.string()));
  return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// a desktop file of the running version whose Exec is `program`
std::string ourDesktopFile(const std::string& program, const std::string& arg)
{
  return "[Desktop Entry]\nType=Application\nExec=" + program + " " + arg +
         "\nX-ModOrganizer-Version=" +
         nxmhandler::currentEnvironment().version.toStdString() + "\n";
}
}  // namespace

TEST(NxmHandlerRegistration, SameVersionAndProgramExistsKeepsTheFile)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto program = t.dir.path() / "Other.AppImage";
  std::ofstream(program) << "x";

  t.setDefault("org.modorganizer.ModOrganizer2.nxm.desktop");
  fs::create_directories(t.data / "applications");
  const auto file =
      t.data / "applications" / "org.modorganizer.ModOrganizer2.nxm.desktop";
  const auto content = ourDesktopFile(program.string(), "%u");
  std::ofstream(file) << content;

  const auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_EQ(readFile(file).toStdString(), content);
  EXPECT_FALSE(
      t.calls().contains("xdg-mime default org.modorganizer.ModOrganizer2.nxm"));
}

TEST(NxmHandlerRegistration, MissingProgramRewritesTheFile)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  t.setDefault("org.modorganizer.ModOrganizer2.nxm.desktop");
  fs::create_directories(t.data / "applications");
  std::ofstream(t.data / "applications" / "org.modorganizer.ModOrganizer2.nxm.desktop")
      << ourDesktopFile("/nao/existe.AppImage", "%u");

  const auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_EQ(nxmhandler::desktopFileProgram(t.desktopFile()),
            QCoreApplication::applicationFilePath())
      << t.desktopFile().toStdString();
}

TEST(NxmHandlerRegistration, ForceAlwaysRewrites)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto program = t.dir.path() / "Other.AppImage";
  std::ofstream(program) << "x";

  t.setDefault("org.modorganizer.ModOrganizer2.nxm.desktop");
  fs::create_directories(t.data / "applications");
  std::ofstream(t.data / "applications" / "org.modorganizer.ModOrganizer2.nxm.desktop")
      << ourDesktopFile(program.string(), "%u");

  const auto [ok, message] = registerAndWait(true);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_EQ(nxmhandler::desktopFileProgram(t.desktopFile()),
            QCoreApplication::applicationFilePath())
      << t.desktopFile().toStdString();
}

TEST(NxmHandlerRegistration, Mo2listKeptWhenSameVersionAndProgramExists)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto program = t.dir.path() / "Other.AppImage";
  std::ofstream(program) << "x";

  // the fake answers the same default for both MIME types: another program
  t.setDefault("other-program.desktop");
  fs::create_directories(t.data / "applications");
  const auto file =
      t.data / "applications" / "org.modorganizer.ModOrganizer2.mo2list.desktop";
  const auto content = ourDesktopFile(program.string(), "%f");
  std::ofstream(file) << content;

  const auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_EQ(readFile(file).toStdString(), content);
  EXPECT_FALSE(t.calls().contains("xdg-mime default ")) << t.calls().toStdString();
  // the MIME package is still written
  EXPECT_TRUE(
      fs::exists(t.data / "mime" / "packages" / "org.modorganizer.mo2list.xml"));
}

namespace
{
constexpr char ModlFile[] = "org.modorganizer.ModOrganizer2.modl.desktop";
}

TEST(ModlLink, ParsesTheLinkOfASite)
{
  // the example of the author of the scheme
  const auto link =
      ModlLink::parse("modl://falloutnv/"
                      "?url=https%3A%2F%2Feddoursul.win%2FCyberware%20TTW%20Patch.7z");
  ASSERT_TRUE(link);
  EXPECT_EQ(link->game, "falloutnv");
  EXPECT_EQ(link->url, "https://eddoursul.win/Cyberware TTW Patch.7z");
  EXPECT_TRUE(link->name.isEmpty());
  EXPECT_TRUE(link->modName.isEmpty());
  EXPECT_TRUE(link->version.isEmpty());
  EXPECT_TRUE(link->source.isEmpty());
}

TEST(ModlLink, ParsesTheOptionalValues)
{
  const auto link = ModlLink::parse(
      "MODL://SkyrimSE/?name=Um%20arquivo&modname=A%26B&version=1.2%2B3&source=ModPub"
      "&url=https%3A%2F%2Fdl.mod.pub%2Ff.7z%3Fa%3D1%26b%3D2");
  ASSERT_TRUE(link);
  EXPECT_EQ(link->game, "skyrimse");
  EXPECT_EQ(link->url, "https://dl.mod.pub/f.7z?a=1&b=2");
  EXPECT_EQ(link->name, "Um arquivo");
  EXPECT_EQ(link->modName, "A&B");
  EXPECT_EQ(link->version, "1.2+3");
  EXPECT_EQ(link->source, "ModPub");
}

TEST(ModlLink, OnlyHttpsUrlsAreAccepted)
{
  for (const char* link :
       {"modl://skyrimse/?url=http%3A%2F%2Fx.org%2Ff.7z",
        "modl://skyrimse/?url=file%3A%2F%2F%2Fetc%2Fpasswd",
        "modl://skyrimse/?url=--help", "modl://skyrimse/?url=https%3A%2F%2F",
        "modl://skyrimse/?url=", "modl://skyrimse/", "modl://",
        "modl:///?url=https%3A%2F%2Fx.org%2Ff.7z",
        "nxm://skyrimse/?url=https%3A%2F%2Fx.org%2Ff.7z", ""}) {
    EXPECT_FALSE(ModlLink::parse(link)) << link;
  }
}

TEST(ModlLink, IsModlLink)
{
  EXPECT_TRUE(ModlLink::isModlLink("modl://skyrimse/?url=x"));
  EXPECT_TRUE(ModlLink::isModlLink("MODL://skyrimse/"));
  EXPECT_FALSE(ModlLink::isModlLink("nxm://skyrimse/mods/1/files/2"));
  EXPECT_FALSE(ModlLink::isModlLink("modl"));
}

TEST(NxmHandler, ModlDesktopFile)
{
  EXPECT_EQ(nxmhandler::modlDesktopFileContent(direct("/opt/mo2/bin/ModOrganizer")),
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Mod Organizer 2 (modl links)\n"
            "Comment=Download mods from modl links with Mod Organizer 2\n"
            "Exec=/opt/mo2/bin/ModOrganizer %u\n"
            "Terminal=false\n"
            "NoDisplay=true\n"
            "MimeType=x-scheme-handler/modl;\n"
            "X-ModOrganizer-Version=\n");
}

TEST(NxmHandlerRegistration, ModlIsRegisteredWhenAsked)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  // the button takes the links over from another program
  t.setDefault("other-program.desktop");

  const auto [ok, message] = waitFor(nxmhandler::registerModlHandler);
  ASSERT_TRUE(ok) << message.toStdString();

  const auto content = readFile(t.data / "applications" / ModlFile);
  EXPECT_EQ(nxmhandler::desktopFileProgram(content),
            QCoreApplication::applicationFilePath())
      << content.toStdString();
  EXPECT_TRUE(t.calls().contains(
      QString("xdg-mime default %1 x-scheme-handler/modl").arg(ModlFile)))
      << t.calls().toStdString();
  EXPECT_TRUE(t.calls().contains("update-desktop-database "));
  EXPECT_TRUE(t.desktopFile().isEmpty()) << "nxm links are not touched";
}

TEST(NxmHandlerRegistration, ModlWithoutXdgMimeFailsAndWritesNothing)
{
  FakeTools t;
  fs::remove(t.bin / "xdg-mime");
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.bin.c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());

  const auto [ok, message] = waitFor(nxmhandler::registerModlHandler);
  EXPECT_FALSE(ok);
  EXPECT_FALSE(message.isEmpty());
  EXPECT_FALSE(fs::exists(t.data / "applications" / ModlFile));
}

// at startup modl links are never taken over, but the desktop file that the button
// wrote follows an AppImage that was moved
TEST(NxmHandlerRegistration, StartupOnlyUpdatesAnExistingModlFile)
{
  FakeTools t;
  ScopedEnv bridge("MO2_VFS_BRIDGE", "direct");
  ScopedEnv appImage("APPIMAGE", nullptr);
  ScopedEnv path("PATH", t.pathWithSh().c_str());
  ScopedEnv xdg("XDG_DATA_HOME", t.data.c_str());
  const auto file = t.data / "applications" / ModlFile;

  auto [ok, message] = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_FALSE(fs::exists(file));

  std::ofstream(file) << ourDesktopFile("/nao/existe.AppImage", "%u");
  std::tie(ok, message) = registerAndWait(false);
  ASSERT_TRUE(ok) << message.toStdString();
  EXPECT_EQ(nxmhandler::desktopFileProgram(readFile(file)),
            QCoreApplication::applicationFilePath());
  EXPECT_FALSE(t.calls().contains("x-scheme-handler/modl"));
}
