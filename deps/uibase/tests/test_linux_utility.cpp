// Linux implementations of the Win32-backed uibase utilities (src/linux). Only built
// on Linux, see tests/CMakeLists.txt.

#include <gtest/gtest.h>

#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <optional>
#include <tuple>

#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#include <QBuffer>
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <QSize>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>

#include <uibase/errorcodes.h>
#include <uibase/linux/inifile.h>
#include <uibase/linux/peicon.h>
#include <uibase/log.h>
#include <uibase/registry.h>
#include <uibase/steamutility.h>
#include <uibase/utility.h>

using namespace MOBase;
using namespace Qt::StringLiterals;

namespace
{

// the functions under test log errors, which requires the default logger (created by
// the application at startup)
class LoggerEnvironment : public testing::Environment
{
public:
  void SetUp() override
  {
    log::LoggerConfiguration conf;
    conf.name     = "uibase-tests";
    conf.maxLevel = log::Debug;
    conf.pattern  = "%^[%Y-%m-%d %H:%M:%S.%e %L] %v%$";
    log::createDefault(conf);
  }
};

[[maybe_unused]] testing::Environment* const g_loggerEnvironment =
    testing::AddGlobalTestEnvironment(new LoggerEnvironment);

// sets an environment variable for the lifetime of the object, restores the previous
// value (or unsets it) afterwards
class ScopedEnv
{
public:
  ScopedEnv(const char* name, const QString& value) : m_name(name)
  {
    if (qEnvironmentVariableIsSet(name)) {
      m_old = qgetenv(name);
    }
    qputenv(name, value.toLocal8Bit());
  }

  ~ScopedEnv()
  {
    if (m_old) {
      qputenv(m_name, *m_old);
    } else {
      qunsetenv(m_name);
    }
  }

  ScopedEnv(const ScopedEnv&)            = delete;
  ScopedEnv& operator=(const ScopedEnv&) = delete;

private:
  const char* m_name;
  std::optional<QByteArray> m_old;
};

void writeFile(const QString& path, const QByteArray& content)
{
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile f(path);
  ASSERT_TRUE(f.open(QIODevice::WriteOnly)) << path.toStdString();
  ASSERT_EQ(f.write(content), content.size());
}

QByteArray readFile(const QString& path)
{
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    return {};
  }
  return f.readAll();
}

QString fixture(const char* name)
{
  return QString::fromUtf8(UIBASE_TEST_DATA_DIR) + "/" + name;
}

}  // namespace

// --- known folders -------------------------------------------------------------

TEST(KnownFolder, DocumentsMatchesQt)
{
  EXPECT_EQ(getKnownFolder(FOLDERID_Documents).path(),
            QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
}

TEST(KnownFolder, ProgramFilesOptionalEmpty)
{
  EXPECT_TRUE(getOptionalKnownFolder(FOLDERID_ProgramFiles).isEmpty());
  EXPECT_TRUE(getOptionalKnownFolder(FOLDERID_ProgramFilesX86).isEmpty());
  EXPECT_TRUE(getOptionalKnownFolder(FOLDERID_Windows).isEmpty());
  EXPECT_TRUE(getOptionalKnownFolder(FOLDERID_OneDrive).isEmpty());
  EXPECT_THROW(getKnownFolder(FOLDERID_ProgramFiles), std::runtime_error);
}

TEST(KnownFolder, XdgDirectories)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv data("XDG_DATA_HOME", tmp.filePath("data"));
  ScopedEnv config("XDG_CONFIG_HOME", tmp.filePath("config"));

  EXPECT_EQ(getKnownFolder(FOLDERID_LocalAppData).path(), tmp.filePath("data"));
  EXPECT_EQ(getKnownFolder(FOLDERID_RoamingAppData).path(), tmp.filePath("config"));
  EXPECT_EQ(getStartMenuDirectory(), QDir::homePath() + "/.local/share/applications");
  EXPECT_EQ(getOptionalKnownFolder(FOLDERID_Desktop),
            QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
}

// --- shell operations ----------------------------------------------------------

TEST(ShellDelete, RecycleMovesToTrash)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv data("XDG_DATA_HOME", tmp.filePath("data"));

  const QString f = tmp.filePath("work/some file.txt");
  writeFile(f, "trash me");

  ASSERT_TRUE(shellDelete({f}, true)) << std::strerror(errno);

  EXPECT_FALSE(QFileInfo::exists(f));
  const QString trashed = tmp.filePath("data/Trash/files/some file.txt");
  EXPECT_EQ(readFile(trashed), "trash me");

  const QString info =
      readFile(tmp.filePath("data/Trash/info/some file.txt.trashinfo"));
  EXPECT_TRUE(info.startsWith("[Trash Info]\n")) << info.toStdString();
  // the path is percent-encoded (the space), '/' is kept
  const QString encoded =
      QString::fromUtf8(QUrl::toPercentEncoding(QFileInfo(f).absoluteFilePath(), "/"));
  EXPECT_TRUE(info.contains("\nPath=" + encoded + "\n")) << info.toStdString();
  EXPECT_TRUE(info.contains(
      QRegularExpression("\nDeletionDate=\\d{4}-\\d\\d-\\d\\dT\\d\\d:\\d\\d:\\d\\d\n")))
      << info.toStdString();
}

TEST(ShellDelete, RecycleKeepsBothOnNameCollision)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv data("XDG_DATA_HOME", tmp.filePath("data"));

  const QString a   = tmp.filePath("a/name.txt");
  const QString b   = tmp.filePath("b/name.txt");
  const QString dir = tmp.filePath("c/name.txt");  // a directory with the same name
  writeFile(a, "first");
  writeFile(b, "second");
  writeFile(dir + "/inner.txt", "third");

  ASSERT_TRUE(shellDelete({a, b, dir}, true)) << std::strerror(errno);

  const QDir files(tmp.filePath("data/Trash/files"));
  const QDir infos(tmp.filePath("data/Trash/info"));
  EXPECT_EQ(files.entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size(), 3);
  EXPECT_EQ(infos.entryList(QDir::Files).size(), 3);
  EXPECT_EQ(readFile(files.filePath("name.txt")), "first");
  EXPECT_EQ(readFile(files.filePath("name.txt.2")), "second");
  EXPECT_EQ(readFile(files.filePath("name.txt.3/inner.txt")), "third");
  EXPECT_TRUE(readFile(infos.filePath("name.txt.2.trashinfo"))
                  .contains("Path=" + QFile::encodeName(b) + "\n"));
}

TEST(ShellDelete, RecycleMissingFileFails)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv data("XDG_DATA_HOME", tmp.filePath("data"));

  errno = 0;
  EXPECT_FALSE(shellDelete({tmp.filePath("missing")}, true));
  EXPECT_EQ(errno, ENOENT);
}

// a file on another file system than the home trash goes to the trash of that file
// system, $topdir/.Trash-$uid, with a path relative to it
TEST(ShellDelete, RecycleOnAnotherFileSystem)
{
  QTemporaryDir home;
  QTemporaryDir other("/dev/shm/mo2-trash-XXXXXX");
  struct stat homeStat, otherStat, topStat;
  if (!home.isValid() || !other.isValid() ||
      ::stat(qPrintable(home.path()), &homeStat) != 0 ||
      ::stat(qPrintable(other.path()), &otherStat) != 0 ||
      ::stat("/dev/shm", &topStat) != 0 || homeStat.st_dev == otherStat.st_dev ||
      topStat.st_dev != otherStat.st_dev) {
    GTEST_SKIP() << "/dev/shm is not another file system";
  }
  ScopedEnv data("XDG_DATA_HOME", home.filePath("data"));

  // unique: the trash may be used by others
  const QString unique = QFileInfo(other.path()).fileName();
  const QString name   = unique + " file.txt";
  const QString trash  = "/dev/shm/.Trash-" + QString::number(::getuid());
  const bool existed   = QFileInfo::exists(trash);
  writeFile(other.filePath(name), "trash me");

  EXPECT_TRUE(shellDelete({other.filePath(name)}, true)) << std::strerror(errno);
  EXPECT_FALSE(QFileInfo::exists(other.filePath(name)));
  EXPECT_FALSE(QFileInfo::exists(home.filePath("data/Trash/files/" + name)));
  EXPECT_EQ(readFile(trash + "/files/" + name), "trash me");
  EXPECT_TRUE(readFile(trash + "/info/" + name + ".trashinfo")
                  .contains("\nPath=" + unique.toUtf8() + "/" + unique.toUtf8() +
                            "%20file.txt\n"));

  struct stat st;
  if (::lstat(qPrintable(trash), &st) == 0 && !existed) {
    EXPECT_EQ(st.st_mode & 07777, 0700u);
  }

  QFile::remove(trash + "/files/" + name);
  QFile::remove(trash + "/info/" + name + ".trashinfo");

  // a file in the top directory itself
  const QString top = "/dev/shm/" + unique + ".top";
  writeFile(top, "top");
  EXPECT_TRUE(shellDelete({top}, true)) << std::strerror(errno);
  EXPECT_FALSE(QFileInfo::exists(top));
  EXPECT_TRUE(readFile(trash + "/info/" + unique + ".top.trashinfo")
                  .contains("\nPath=" + unique.toUtf8() + ".top\n"));
  QFile::remove(top);
  QFile::remove(trash + "/files/" + unique + ".top");
  QFile::remove(trash + "/info/" + unique + ".top.trashinfo");

  if (!existed) {
    // only removes empty directories
    QDir().rmdir(trash + "/files");
    QDir().rmdir(trash + "/info");
    QDir().rmdir(trash);
  }
}

TEST(ShellDelete, RecycleWithTrailingSlash)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv data("XDG_DATA_HOME", tmp.filePath("data"));

  writeFile(tmp.filePath("work/folder/inner.txt"), "inner");

  ASSERT_TRUE(shellDelete({tmp.filePath("work/folder/")}, true))
      << std::strerror(errno);

  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("work/folder")));
  EXPECT_EQ(readFile(tmp.filePath("data/Trash/files/folder/inner.txt")), "inner");
  EXPECT_TRUE(
      readFile(tmp.filePath("data/Trash/info/folder.trashinfo"))
          .contains("Path=" + QFile::encodeName(tmp.filePath("work/folder")) + "\n"));
}

TEST(ShellDelete, PermanentRemovesTree)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv data("XDG_DATA_HOME", tmp.filePath("data"));

  writeFile(tmp.filePath("tree/a/b/c.txt"), "x");
  writeFile(tmp.filePath("single.txt"), "y");

  ASSERT_TRUE(shellDelete({tmp.filePath("tree"), tmp.filePath("single.txt")}, false));
  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("tree")));
  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("single.txt")));
  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("data/Trash")));
}

TEST(ShellMove, CrossDirectory)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());

  const QString src = tmp.filePath("from/mod");
  writeFile(src + "/top.txt", "top");
  writeFile(src + "/meshes/level1.nif", "one");
  writeFile(src + "/meshes/deeper/level2.nif", "two");

  const QString dst = tmp.filePath("to/elsewhere/mod");
  QDir().mkpath(tmp.filePath("to/elsewhere"));

  ASSERT_TRUE(shellMove(src, dst)) << std::strerror(errno);

  EXPECT_FALSE(QFileInfo::exists(src));
  EXPECT_EQ(readFile(dst + "/top.txt"), "top");
  EXPECT_EQ(readFile(dst + "/meshes/level1.nif"), "one");
  EXPECT_EQ(readFile(dst + "/meshes/deeper/level2.nif"), "two");
}

TEST(ShellMove, IntoExistingDirectory)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());

  writeFile(tmp.filePath("a.txt"), "a");
  writeFile(tmp.filePath("b.txt"), "b");
  QDir().mkpath(tmp.filePath("target"));

  ASSERT_TRUE(shellMove(QStringList{tmp.filePath("a.txt"), tmp.filePath("b.txt")},
                        QStringList{tmp.filePath("target")}));
  EXPECT_EQ(readFile(tmp.filePath("target/a.txt")), "a");
  EXPECT_EQ(readFile(tmp.filePath("target/b.txt")), "b");
  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("a.txt")));
}

TEST(ShellMove, CreatesMissingParentDirectories)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());

  writeFile(tmp.filePath("file.txt"), "file");
  writeFile(tmp.filePath("dir/inner.txt"), "inner");

  ASSERT_TRUE(shellMove(tmp.filePath("file.txt"), tmp.filePath("new/parents/file.txt")))
      << std::strerror(errno);
  EXPECT_EQ(readFile(tmp.filePath("new/parents/file.txt")), "file");
  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("file.txt")));

  ASSERT_TRUE(shellMove(QStringList{tmp.filePath("dir")},
                        QStringList{tmp.filePath("other/parents/dir")}))
      << std::strerror(errno);
  EXPECT_EQ(readFile(tmp.filePath("other/parents/dir/inner.txt")), "inner");
  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("dir")));
}

TEST(ShellCopy, CreatesMissingParentDirectories)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());

  writeFile(tmp.filePath("file.txt"), "file");
  writeFile(tmp.filePath("dir/inner.txt"), "inner");

  ASSERT_TRUE(shellCopy(tmp.filePath("file.txt"), tmp.filePath("a/b/c/file.txt")))
      << std::strerror(errno);
  EXPECT_EQ(readFile(tmp.filePath("a/b/c/file.txt")), "file");
  EXPECT_TRUE(QFileInfo::exists(tmp.filePath("file.txt")));

  ASSERT_TRUE(shellCopy(tmp.filePath("dir"), tmp.filePath("x/y/dir")))
      << std::strerror(errno);
  EXPECT_EQ(readFile(tmp.filePath("x/y/dir/inner.txt")), "inner");
}

TEST(ShellCopy, CopiesTreeAndWildcard)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());

  writeFile(tmp.filePath("src/x.txt"), "x");
  writeFile(tmp.filePath("src/sub/y.txt"), "y");

  ASSERT_TRUE(shellCopy(tmp.filePath("src"), tmp.filePath("copy")));
  EXPECT_EQ(readFile(tmp.filePath("copy/x.txt")), "x");
  EXPECT_EQ(readFile(tmp.filePath("copy/sub/y.txt")), "y");
  EXPECT_TRUE(QFileInfo::exists(tmp.filePath("src/sub/y.txt")));

  QDir().mkpath(tmp.filePath("flat"));
  ASSERT_TRUE(shellCopy(tmp.filePath("src/*"), tmp.filePath("flat"), true));
  EXPECT_EQ(readFile(tmp.filePath("flat/x.txt")), "x");
  EXPECT_EQ(readFile(tmp.filePath("flat/sub/y.txt")), "y");
}

TEST(ShellRename, RenamesAndReportsErrno)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());

  writeFile(tmp.filePath("old.txt"), "content");
  ASSERT_TRUE(shellRename(tmp.filePath("old.txt"), tmp.filePath("new.txt")));
  EXPECT_EQ(readFile(tmp.filePath("new.txt")), "content");

  errno = 0;
  EXPECT_FALSE(shellRename(tmp.filePath("old.txt"), tmp.filePath("other.txt")));
  EXPECT_EQ(errno, ENOENT);

  const auto r = shell::Rename(QFileInfo(tmp.filePath("old.txt")),
                               QFileInfo(tmp.filePath("other.txt")));
  EXPECT_FALSE(r.success());
  EXPECT_EQ(r.message(), QString::fromStdWString(formatSystemMessage(ENOENT)));
}

// * and ? are valid in the names of files on Linux: a name that exists is that file
// only
TEST(ShellDelete, ExistingNameWithWildcardIsNotExpanded)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv data("XDG_DATA_HOME", tmp.filePath("data"));

  for (const bool recycle : {false, true}) {
    writeFile(tmp.filePath("mods/Mod */a.txt"), "x");
    writeFile(tmp.filePath("mods/Mod A/a.txt"), "x");
    writeFile(tmp.filePath("mods/what?.txt"), "x");
    writeFile(tmp.filePath("mods/whats.txt"), "x");

    ASSERT_TRUE(shellDelete(
        {tmp.filePath("mods/Mod *"), tmp.filePath("mods/what?.txt")}, recycle));

    EXPECT_FALSE(QFileInfo::exists(tmp.filePath("mods/Mod *")));
    EXPECT_FALSE(QFileInfo::exists(tmp.filePath("mods/what?.txt")));
    EXPECT_TRUE(QFileInfo::exists(tmp.filePath("mods/Mod A/a.txt")));
    EXPECT_TRUE(QFileInfo::exists(tmp.filePath("mods/whats.txt")));
  }

  // without a file of that name it is still a wildcard
  ASSERT_TRUE(shellDelete({tmp.filePath("mods/what?.txt")}, false));
  EXPECT_FALSE(QFileInfo::exists(tmp.filePath("mods/whats.txt")));
}

TEST(ShellMove, ExistingNameWithWildcardIsNotExpanded)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  writeFile(tmp.filePath("save *.ess"), "star");
  writeFile(tmp.filePath("save 1.ess"), "one");

  // a pair of names: the destination is a file, not a directory
  ASSERT_TRUE(shellMove(tmp.filePath("save *.ess"), tmp.filePath("moved.ess")));
  EXPECT_EQ(readFile(tmp.filePath("moved.ess")), "star");
  EXPECT_EQ(readFile(tmp.filePath("save 1.ess")), "one");
}

TEST(ShellMove, ContentsOfDirectory)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  writeFile(tmp.filePath("overwrite/a.txt"), "a");
  writeFile(tmp.filePath("overwrite/.hidden"), "h");
  writeFile(tmp.filePath("overwrite/SKSE/b.txt"), "b");
  writeFile(tmp.filePath("mod/SKSE/c.txt"), "c");

  ASSERT_TRUE(shellMove(tmp.filePath("overwrite/*"), tmp.filePath("mod"), false));
  EXPECT_EQ(readFile(tmp.filePath("mod/a.txt")), "a");
  EXPECT_EQ(readFile(tmp.filePath("mod/.hidden")), "h");
  EXPECT_EQ(readFile(tmp.filePath("mod/SKSE/b.txt")), "b");
  EXPECT_EQ(readFile(tmp.filePath("mod/SKSE/c.txt")), "c");
  EXPECT_TRUE(QDir(tmp.filePath("overwrite"))
                  .isEmpty(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot));
}

// --- links (shell::Open(QUrl) and SetUrlHandler()) --------------------------------

namespace
{

// fake programs in a PATH of their own, before the real one: each writes its name and
// its arguments, one per line, to <program>.args
class ShellOpenUrl : public testing::Test
{
protected:
  void SetUp() override
  {
    ASSERT_TRUE(m_tmp.isValid());
    writeProgram("bin/xdg-open");
    m_path.emplace("PATH", m_tmp.filePath("bin") + ":" + qEnvironmentVariable("PATH"));
    // the tests may run in a distrobox
    m_container.emplace("CONTAINER_ID", "");
  }

  void TearDown() override { shell::SetUrlHandler(""); }

  void writeProgram(const QString& name, const QByteArray& last = "")
  {
    const QString path = m_tmp.filePath(name);
    writeFile(path, "#!/bin/sh\n"
                    "printf '%s\\n' \"$@\" > \"$0.tmp\"\n"
                    "mv \"$0.tmp\" \"$0.args\"\n" +
                        last);
    ASSERT_TRUE(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner |
                                                QFile::ExeOwner));
  }

  // the arguments the program was started with (it is detached: waits for them)
  QStringList args(const QString& name) const
  {
    const QString path = m_tmp.filePath(name + ".args");
    for (int i = 0; i < 500 && !QFile::exists(path); ++i) {
      QThread::msleep(10);
    }
    if (!QFile::exists(path)) {
      return {"(not started)"};
    }
    auto lines = QString::fromUtf8(readFile(path)).split('\n');
    lines.removeLast();
    return lines;
  }

  bool started(const QString& name) const
  {
    return QFile::exists(m_tmp.filePath(name + ".args"));
  }

  QTemporaryDir m_tmp;
  std::optional<ScopedEnv> m_path, m_container;
};

}  // namespace

TEST_F(ShellOpenUrl, SystemHandlerWithoutCommand)
{
  shell::SetUrlHandler("");
  EXPECT_TRUE(shell::Open(QUrl("https://example.com/a?b=c")).success());
  EXPECT_EQ(args("bin/xdg-open"), QStringList{"https://example.com/a?b=c"});
}

TEST_F(ShellOpenUrl, CustomCommand)
{
  writeProgram("my browser/run");
  shell::SetUrlHandler("\"" + m_tmp.filePath("my browser/run") +
                       "\" --new-window \"%1\" --app=%1 100%%");

  EXPECT_TRUE(shell::Open(QUrl("https://example.com/a%20b?c=%1&d=%%")).success());

  // the placeholders in the url itself are not replaced
  const auto url =
      QUrl("https://example.com/a%20b?c=%1&d=%%").toString(QUrl::FullyEncoded);
  EXPECT_EQ(args("my browser/run"),
            (QStringList{"--new-window", url, "--app=" + url, "100%"}));
  EXPECT_FALSE(started("bin/xdg-open"));
}

TEST_F(ShellOpenUrl, UrlIsOneArgument)
{
  writeProgram("bin/browser");
  shell::SetUrlHandler("browser %1");

  const QString mark = m_tmp.filePath("mark");
  const QUrl url("https://example.com/\" --evil \"; touch " + mark + "; $(touch " +
                 mark + ") `touch " + mark + "`");
  EXPECT_TRUE(shell::Open(url).success());

  EXPECT_EQ(args("bin/browser"), QStringList{url.toString(QUrl::FullyEncoded)});
  EXPECT_FALSE(QFile::exists(mark));
}

TEST_F(ShellOpenUrl, UrlIsNeverAnOption)
{
  writeProgram("bin/browser");
  shell::SetUrlHandler("browser %1");

  auto r = shell::Open(QUrl("--load-extension=/tmp/evil"));
  EXPECT_FALSE(r.success());
  EXPECT_EQ(r.error(), static_cast<DWORD>(EINVAL));
  EXPECT_FALSE(started("bin/browser"));
}

// like on Windows, the command runs as it is, without the url
TEST_F(ShellOpenUrl, CommandWithoutPlaceholder)
{
  writeProgram("bin/browser");
  shell::SetUrlHandler("browser --new-window");
  EXPECT_TRUE(shell::Open(QUrl("https://example.com")).success());
  EXPECT_EQ(args("bin/browser"), QStringList{"--new-window"});
}

// like on Windows, there is no fallback to the system handler
TEST_F(ShellOpenUrl, InvalidCommandFails)
{
  writeFile(m_tmp.filePath("not-executable"), "");

  const std::pair<QString, int> commands[] = {
      {"mo2-no-such-browser \"%1\"", ENOENT},
      {m_tmp.filePath("missing") + " \"%1\"", ENOENT},
      {m_tmp.filePath("not-executable") + " \"%1\"", EACCES},
      {"%1", ENOENT},
      {"  ", EINVAL},
  };

  for (const auto& [command, error] : commands) {
    shell::SetUrlHandler(command);
    auto r = shell::Open(QUrl("https://example.com"));
    EXPECT_FALSE(r.success()) << command.toStdString();
    EXPECT_EQ(r.error(), static_cast<DWORD>(error)) << command.toStdString();
  }

  EXPECT_FALSE(started("bin/xdg-open"));
}

TEST_F(ShellOpenUrl, FilesKeepTheSystemHandler)
{
  writeProgram("bin/browser");
  writeFile(m_tmp.filePath("file.txt"), "");
  shell::SetUrlHandler("browser %1");
  EXPECT_TRUE(shell::Open(m_tmp.filePath("file.txt")).success());
  EXPECT_EQ(args("bin/xdg-open"),
            QStringList{QUrl::fromLocalFile(m_tmp.filePath("file.txt")).toString()});
  EXPECT_FALSE(started("bin/browser"));
}

// in a distrobox the browser is a program of the host, like xdg-open
TEST_F(ShellOpenUrl, CustomCommandRunsOnTheHostOfADistrobox)
{
  const ScopedEnv container("CONTAINER_ID", "box");
  // the first call asks whether the host has the browser, the second starts it
  writeProgram("bin/distrobox-host-exec",
               "[ \"$1\" != sh ] || mv \"$0.args\" \"$0.check\"\n"
               "[ \"$5\" != missing ]\n");

  shell::SetUrlHandler("firefox --new-tab \"%1\"");
  EXPECT_TRUE(shell::Open(QUrl("https://example.com")).success());
  EXPECT_EQ(args("bin/distrobox-host-exec"),
            (QStringList{"firefox", "--new-tab", "https://example.com"}));
  EXPECT_TRUE(QFile::remove(m_tmp.filePath("bin/distrobox-host-exec.args")));

  shell::SetUrlHandler("missing \"%1\"");
  auto r = shell::Open(QUrl("https://example.com"));
  EXPECT_FALSE(r.success());
  EXPECT_EQ(r.error(), static_cast<DWORD>(ENOENT));
  EXPECT_FALSE(started("bin/distrobox-host-exec"));

  // a command that already goes to the host is not sent there twice
  shell::SetUrlHandler("distrobox-host-exec firefox %1");
  EXPECT_TRUE(shell::Open(QUrl("https://example.com")).success());
  EXPECT_EQ(args("bin/distrobox-host-exec"),
            (QStringList{"firefox", "https://example.com"}));
}

// --- INI files (WritePrivateProfileString) ---------------------------------------

TEST(Registry, WritesIni)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("test.ini");
  const auto wpath   = path.toStdWString();

  writeFile(path, "[General]\r\nfoo=1\r\n");
  ASSERT_TRUE(WriteRegistryValue(L"general", L"FOO", L"2", wpath.c_str()));
  EXPECT_EQ(readFile(path), "[General]\r\nfoo=2\r\n");

  ASSERT_TRUE(WriteRegistryValue(L"Display", L"iSize W", L"1920", wpath.c_str()));
  EXPECT_EQ(readFile(path), "[General]\r\nfoo=2\r\n[Display]\r\niSize W=1920\r\n");

  // new key in an existing section goes after the section's last entry
  ASSERT_TRUE(WriteRegistryValue(L"GENERAL", L"bar", L"x y", wpath.c_str()));
  EXPECT_EQ(readFile(path),
            "[General]\r\nfoo=2\r\nbar=x y\r\n[Display]\r\niSize W=1920\r\n");
}

TEST(Registry, KeepsLfAndOtherLines)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("lf.ini");
  const auto wpath   = path.toStdWString();

  writeFile(path, "; comment\n[A]\n  key = old  \nother=1\n\n[B]\nkey=b\n");
  ASSERT_TRUE(WriteRegistryValue(L"a", L"KEY", L"new", wpath.c_str()));
  EXPECT_EQ(readFile(path), "; comment\n[A]\n  key=new\nother=1\n\n[B]\nkey=b\n");

  ASSERT_TRUE(WriteRegistryValue(L"A", L"third", L"3", wpath.c_str()));
  EXPECT_EQ(readFile(path),
            "; comment\n[A]\n  key=new\nother=1\nthird=3\n\n[B]\nkey=b\n");
}

TEST(Registry, CreatesMissingFile)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("new.ini");
  const auto wpath   = path.toStdWString();

  ASSERT_TRUE(
      WriteRegistryValue(L"Launcher", L"bEnableFileSelection", L"1", wpath.c_str()));
  EXPECT_EQ(readFile(path), "[Launcher]\r\nbEnableFileSelection=1\r\n");
}

TEST(Registry, FailsWithoutDirectory)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const auto wpath = tmp.filePath("missing/dir/x.ini").toStdWString();

  errno = 0;
  EXPECT_FALSE(WriteRegistryValue(L"A", L"b", L"c", wpath.c_str()));
  EXPECT_EQ(errno, ENOENT);
}

// a write that fails halfway (disk full, here the limit of the size of a file) must not
// lose what the file had
TEST(Registry, FailedWriteKeepsTheFile)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("big.ini");
  const auto wpath   = path.toStdWString();

  const QByteArray content = "[A]\r\nkey=old\r\n; " + QByteArray(8000, 'x') + "\r\n";
  writeFile(path, content);

  struct rlimit old;
  ASSERT_EQ(::getrlimit(RLIMIT_FSIZE, &old), 0);
  auto* oldHandler     = std::signal(SIGXFSZ, SIG_IGN);
  struct rlimit limit  = old;
  limit.rlim_cur       = 4096;
  const bool limited   = ::setrlimit(RLIMIT_FSIZE, &limit) == 0;
  errno                = 0;
  const bool written   = WriteRegistryValue(L"A", L"key", L"new", wpath.c_str());
  const int writeErrno = errno;
  ::setrlimit(RLIMIT_FSIZE, &old);
  std::signal(SIGXFSZ, oldHandler);

  ASSERT_TRUE(limited);
  EXPECT_FALSE(written);
  EXPECT_EQ(writeErrno, EFBIG);
  EXPECT_TRUE(readFile(path) == content) << readFile(path).size() << " bytes left";

  // nothing else is left behind
  EXPECT_EQ(QDir(tmp.path()).entryList(QDir::Files | QDir::Hidden),
            QStringList{"big.ini"});
}

TEST(Registry, KeepsPermissionsAndLinks)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("real/file.ini");
  const QString link = tmp.filePath("link.ini");
  const QString hard = tmp.filePath("hard.ini");

  writeFile(path, "[A]\nkey=1\n");
  ASSERT_EQ(::chmod(qPrintable(path), 0640), 0);
  ASSERT_EQ(::symlink("real/file.ini", qPrintable(link)), 0);

  ASSERT_TRUE(WriteRegistryValue(L"A", L"key", L"2", link.toStdWString().c_str()));
  EXPECT_TRUE(QFileInfo(link).isSymLink());
  EXPECT_EQ(readFile(path), "[A]\nkey=2\n");

  struct stat st;
  ASSERT_EQ(::stat(qPrintable(path), &st), 0);
  EXPECT_EQ(st.st_mode & 07777, 0640u);

  // both names keep showing the same file
  ASSERT_EQ(::link(qPrintable(path), qPrintable(hard)), 0);
  ASSERT_TRUE(WriteRegistryValue(L"A", L"key", L"3", path.toStdWString().c_str()));
  EXPECT_EQ(readFile(hard), "[A]\nkey=3\n");
}

TEST(Registry, ReadOnlyFileAndDirectory)
{
  if (::geteuid() == 0) {
    GTEST_SKIP() << "root ignores the permissions";
  }

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("dir/file.ini");
  const QString dir  = tmp.filePath("dir");
  const auto wpath   = path.toStdWString();
  writeFile(path, "[A]\nkey=1\n");

  // a read-only file is refused, although its directory would allow replacing it
  ASSERT_EQ(::chmod(qPrintable(path), 0444), 0);
  errno = 0;
  EXPECT_FALSE(WriteRegistryValue(L"A", L"key", L"2", wpath.c_str()));
  EXPECT_EQ(errno, EACCES);
  EXPECT_EQ(readFile(path), "[A]\nkey=1\n");

  // a writable file in a read-only directory can only be written in place
  ASSERT_EQ(::chmod(qPrintable(path), 0644), 0);
  ASSERT_EQ(::chmod(qPrintable(dir), 0555), 0);
  EXPECT_TRUE(WriteRegistryValue(L"A", L"key", L"3", wpath.c_str()));
  ASSERT_EQ(::chmod(qPrintable(dir), 0755), 0);
  EXPECT_EQ(readFile(path), "[A]\nkey=3\n");
}

// UTF-16LE with a BOM, as Windows writes it
QByteArray utf16(const QString& text)
{
  QByteArray data("\xff\xfe");
  for (const QChar c : text) {
    data += static_cast<char>(c.unicode() & 0xff);
    data += static_cast<char>(c.unicode() >> 8);
  }
  return data;
}

QString readIniValue(const QString& path, const wchar_t* section, const wchar_t* key)
{
  wchar_t buffer[256];
  const DWORD n = MOBase::linux::getPrivateProfileString(
      section, key, L"<missing>", buffer, 256, path.toStdWString().c_str());
  return QString::fromWCharArray(buffer, static_cast<qsizetype>(n));
}

TEST(Registry, KeepsUtf16)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("utf16.ini");
  const auto wpath   = path.toStdWString();

  writeFile(path, utf16(u"; caf\u00e9 \u0a0d\r\n[A]\r\nkey=1\r\n\r\n[B]\r\nx=1"_s));
  ASSERT_TRUE(WriteRegistryValue(L"a", L"KEY", L"\u65e5\u672c", wpath.c_str()));
  ASSERT_TRUE(WriteRegistryValue(L"A", L"\u00e9", L"2", wpath.c_str()));
  ASSERT_TRUE(WriteRegistryValue(L"B", L"y", L"3", wpath.c_str()));
  EXPECT_EQ(readFile(path),
            utf16(u"; caf\u00e9 \u0a0d\r\n[A]\r\nkey=\u65e5\u672c\r\n\u00e9=2\r\n"
                  u"\r\n[B]\r\nx=1\r\ny=3\r\n"_s));
  EXPECT_EQ(readIniValue(path, L"A", L"key"), u"\u65e5\u672c"_s);

  // a file with only the BOM is one too
  writeFile(path, utf16({}));
  ASSERT_TRUE(WriteRegistryValue(L"A", L"k", L"v", wpath.c_str()));
  EXPECT_EQ(readFile(path), utf16(u"[A]\r\nk=v\r\n"_s));
}

TEST(Registry, KeepsUtf8)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("utf8.ini");
  const auto wpath   = path.toStdWString();

  // with and without a BOM
  for (const QByteArray bom : {"\xef\xbb\xbf", ""}) {
    writeFile(path, bom + "[A]\nname=caf\xc3\xa9\nkey=1\n");
    ASSERT_TRUE(WriteRegistryValue(L"A", L"key", L"\u65e5", wpath.c_str()));
    EXPECT_EQ(readFile(path), bom + "[A]\nname=caf\xc3\xa9\nkey=\xe6\x97\xa5\n");
    EXPECT_EQ(readIniValue(path, L"A", L"key"), u"\u65e5"_s);
  }
}

TEST(Registry, KeepsAnsi)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("ansi.ini");
  const auto wpath   = path.toStdWString();

  // 0x81 isn't assigned in Windows-1252, it must survive as well
  writeFile(path, "; \x81\x93\xff\r\n[A]\r\ncaf\xe9=1\r\nkey=1\r\n");
  ASSERT_TRUE(WriteRegistryValue(L"A", L"key", L"\u00e9\u2019", wpath.c_str()));
  ASSERT_TRUE(WriteRegistryValue(L"A", L"CAF\u00c9", L"2", wpath.c_str()));

  const QByteArray expected = "; \x81\x93\xff\r\n[A]\r\ncaf\xe9=2\r\nkey=\xe9\x92\r\n";
  EXPECT_EQ(readFile(path), expected);
  EXPECT_EQ(readIniValue(path, L"A", L"key"), u"\u00e9\u2019"_s);

  // what the code page doesn't have is refused, in a value, a key or a section
  for (const auto& [section, key, value] :
       {std::tuple{L"A", L"key", L"\u65e5"}, std::tuple{L"A", L"\u65e5", L"1"},
        std::tuple{L"\u65e5", L"key", L"1"}}) {
    errno = 0;
    EXPECT_FALSE(WriteRegistryValue(section, key, value, wpath.c_str()));
    EXPECT_EQ(errno, EILSEQ);
    EXPECT_EQ(readFile(path), expected);
  }

  // a BOM doesn't make the rest valid UTF-8
  writeFile(path, "\xef\xbb\xbf[A]\nname=caf\xe9\nkey=1\n");
  ASSERT_TRUE(WriteRegistryValue(L"A", L"key", L"\u00e9", wpath.c_str()));
  EXPECT_EQ(readFile(path), "\xef\xbb\xbf[A]\nname=caf\xe9\nkey=\xe9\n");
  EXPECT_EQ(readIniValue(path, L"A", L"name"), u"caf\u00e9"_s);
}

// new files and files with only ASCII get the encoding the games read; the reader has
// to find the same text again
TEST(Registry, NewTextIsAnsi)
{
  QTemporaryDir dir;
  const QString path = dir.filePath("test.ini");
  const auto write   = [&](const wchar_t* value) {
    return WriteRegistryValue(L"A", L"key", value, path.toStdWString().c_str());
  };

  // new file
  EXPECT_TRUE(write(L"caf\u00e9"));
  EXPECT_EQ(readFile(path), "[A]\r\nkey=caf\xe9\r\n");

  // only ASCII
  writeFile(path, "[A]\nkey=1\n");
  EXPECT_TRUE(write(L"caf\u00e9"));
  EXPECT_EQ(readFile(path), "[A]\nkey=caf\xe9\n");

  // not in Windows-1252
  writeFile(path, "[A]\nkey=1\n");
  EXPECT_TRUE(write(L"\u65e5"));
  EXPECT_EQ(readFile(path), "[A]\nkey=\xe6\x97\xa5\n");

  // the ANSI bytes would be read as the UTF-8 of another text
  writeFile(path, "[A]\nkey=1\n");
  EXPECT_TRUE(write(L"\u00c3\u00a9"));
  EXPECT_EQ(readFile(path), "[A]\nkey=\xc3\x83\xc2\xa9\n");

  // a BOM says it's UTF-8
  writeFile(path, "\xef\xbb\xbf[A]\nkey=1\n");
  EXPECT_TRUE(write(L"caf\u00e9"));
  EXPECT_EQ(readFile(path), "\xef\xbb\xbf[A]\nkey=caf\xc3\xa9\n");
}

TEST(Registry, RefusesBrokenEncodings)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("broken.ini");
  const auto wpath   = path.toStdWString();

  // UTF-16BE, which Windows doesn't read either, and half a UTF-16 character
  for (const QByteArray& content :
       {QByteArray("\xfe\xff\0[\0A\0]", 8), QByteArray("\xff\xfe[\0A\0]\0\n", 9)}) {
    writeFile(path, content);
    errno = 0;
    EXPECT_FALSE(WriteRegistryValue(L"A", L"key", L"1", wpath.c_str()));
    EXPECT_EQ(errno, EILSEQ);
    EXPECT_EQ(readFile(path), content);
  }
}

// the reader and the writer use the first section of a name, like Windows
TEST(Registry, RepeatedSection)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("repeated.ini");
  const auto wpath   = path.toStdWString();

  writeFile(path, "[A]\na=1\n[B]\n[a]\na=2\nb=3\n");
  EXPECT_EQ(readIniValue(path, L"A", L"b"), u"<missing>"_s);

  ASSERT_TRUE(WriteRegistryValue(L"A", L"b", L"4", wpath.c_str()));
  EXPECT_EQ(readFile(path), "[A]\na=1\nb=4\n[B]\n[a]\na=2\nb=3\n");
  EXPECT_EQ(readIniValue(path, L"A", L"b"), u"4"_s);

  // a removed key doesn't come back from the other section
  ASSERT_TRUE(WriteRegistryValue(L"A", L"b", nullptr, wpath.c_str()));
  EXPECT_EQ(readFile(path), "[A]\na=1\n[B]\n[a]\na=2\nb=3\n");
  EXPECT_EQ(readIniValue(path, L"A", L"b"), u"<missing>"_s);

  ASSERT_TRUE(WriteRegistryValue(L"A", nullptr, nullptr, wpath.c_str()));
  EXPECT_EQ(readFile(path), "[B]\n[a]\na=2\nb=3\n");
  EXPECT_EQ(readIniValue(path, L"A", L"b"), u"3"_s);

  // the closing bracket isn't needed
  writeFile(path, "[A\na=1\n[A]\na=2\n");
  ASSERT_TRUE(WriteRegistryValue(L"A", L"a", L"3", wpath.c_str()));
  EXPECT_EQ(readFile(path), "[A\na=3\n[A]\na=2\n");
  EXPECT_EQ(readIniValue(path, L"A", L"a"), u"3"_s);
}

// --- PE version resources --------------------------------------------------------

TEST(FileVersion, ReadsPe)
{
  EXPECT_EQ(getFileVersion(fixture("version.exe")), "1.2.3.4");
  EXPECT_EQ(getProductVersion(fixture("version.exe")), "5.6.7-fixture");

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString text = tmp.filePath("text.exe");
  writeFile(text, "this is not a PE file\n");
  EXPECT_EQ(getFileVersion(text), "");
  EXPECT_EQ(getProductVersion(text), "");
  EXPECT_EQ(getFileVersion(tmp.filePath("missing.exe")), "");
}

TEST(FileVersion, MalformedPeIsRejected)
{
  const QByteArray pe = readFile(fixture("version.exe"));
  ASSERT_FALSE(pe.isEmpty());

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("bad.exe");

  // every truncation must be handled without reading past the end of the file
  for (qsizetype n = 0; n < pe.size(); n += 7) {
    writeFile(path, pe.left(n));
    const QString v = getFileVersion(path);
    EXPECT_TRUE(v.isEmpty() || v == "1.2.3.4") << n;
    getProductVersion(path);
  }

  // corrupt every 32-bit field with large values (offsets, sizes, counts)
  for (qsizetype i = 0; i + 4 <= pe.size(); i += 2) {
    QByteArray bad = pe;
    bad[i] = bad[i + 1] = bad[i + 2] = bad[i + 3] = char(0xff);
    writeFile(path, bad);
    getFileVersion(path);
    getProductVersion(path);
  }
}

// --- iconForExecutable -------------------------------------------------------------

TEST(IconForExecutable, ImagesFromFixture)
{
  if (!QImageReader::supportedImageFormats().contains("ico")) {
    GTEST_SKIP() << "the ico image format plugin is not available";
  }

  const auto images = details::peIconImages(fixture("icon.exe"));
  ASSERT_EQ(images.size(), 2u);
  QList<QSize> sizes;
  for (const auto& image : images) {
    EXPECT_FALSE(image.isNull());
    sizes.append(image.size());
  }
  EXPECT_TRUE(sizes.contains(QSize(16, 16)));
  EXPECT_TRUE(sizes.contains(QSize(32, 32)));
}

TEST(IconForExecutable, NoIconGivesNoImages)
{
  EXPECT_TRUE(details::peIconImages(fixture("version.exe")).empty());
  EXPECT_TRUE(details::peIconImages("/nonexistent/missing.exe").empty());
}

TEST(IconForExecutable, CacheFollowsFileChanges)
{
  if (!QImageReader::supportedImageFormats().contains("ico")) {
    GTEST_SKIP() << "the ico image format plugin is not available";
  }

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString copy = tmp.filePath("copy.exe");
  ASSERT_TRUE(QFile::copy(fixture("icon.exe"), copy));
  EXPECT_EQ(details::peIconImages(copy).size(), 2u);

  const QDateTime before = QFileInfo(copy).lastModified();
  ASSERT_TRUE(QFile::remove(copy));
  ASSERT_TRUE(QFile::copy(fixture("version.exe"), copy));
  QFile f(copy);
  ASSERT_TRUE(f.open(QIODevice::ReadWrite));
  ASSERT_TRUE(f.setFileTime(before.addSecs(1), QFileDevice::FileModificationTime));
  f.close();

  EXPECT_TRUE(details::peIconImages(copy).empty());
}

// --- PE icons ----------------------------------------------------------------------

TEST(PeIcon, ReadsGroup)
{
  const auto ico = details::readPeIcon(fixture("icon.exe"));
  ASSERT_TRUE(ico.has_value());
  ASSERT_GE(ico->size(), 6);
  EXPECT_EQ(ico->left(6), QByteArray("\0\0\1\0\2\0", 6));

  if (!QImageReader::supportedImageFormats().contains("ico")) {
    GTEST_SKIP() << "the ico image format plugin is not available";
  }

  QByteArray bytes = *ico;
  QBuffer buffer(&bytes);
  ASSERT_TRUE(buffer.open(QIODevice::ReadOnly));
  QImageReader reader(&buffer, "ico");
  ASSERT_EQ(reader.imageCount(), 2);

  QList<QSize> sizes;
  for (int i = 0; i < reader.imageCount(); ++i) {
    ASSERT_TRUE(reader.jumpToImage(i));
    const QImage image = reader.read();
    ASSERT_FALSE(image.isNull());
    sizes.append(image.size());
  }
  EXPECT_TRUE(sizes.contains(QSize(16, 16)));
  EXPECT_TRUE(sizes.contains(QSize(32, 32)));
}

TEST(PeIcon, NoIconResource)
{
  EXPECT_FALSE(details::readPeIcon(fixture("version.exe")).has_value());

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString text = tmp.filePath("text.exe");
  writeFile(text, "this is not a PE file\n");
  EXPECT_FALSE(details::readPeIcon(text).has_value());
  EXPECT_FALSE(details::readPeIcon(tmp.filePath("missing.exe")).has_value());
}

TEST(PeIcon, MalformedIsRejected)
{
  const QByteArray pe = readFile(fixture("icon.exe"));
  ASSERT_FALSE(pe.isEmpty());

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("bad.exe");

  const auto check = [&](const QByteArray& data) {
    writeFile(path, data);
    const auto ico = details::readPeIcon(path);
    if (ico) {
      EXPECT_TRUE(ico->startsWith(QByteArray("\0\0\1\0", 4)));
    }
  };

  for (qsizetype n = 0; n < pe.size(); n += 7) {
    check(pe.left(n));
  }

  for (qsizetype i = 0; i + 4 <= pe.size(); i += 2) {
    QByteArray bad = pe;
    bad[i] = bad[i + 1] = bad[i + 2] = bad[i + 3] = char(0xff);
    check(bad);
  }
}

namespace
{

// sets the IHDR width and height of the `index`-th PNG in `pe` (big-endian)
void patchPngSize(QByteArray& pe, int index, std::uint32_t size)
{
  qsizetype at = -1;
  for (int i = 0; i <= index; ++i) {
    at = pe.indexOf("IHDR", at + 1);
    ASSERT_GE(at, 0);
  }
  for (int k = 0; k < 2; ++k) {
    for (int b = 0; b < 4; ++b) {
      pe[at + 4 + 4 * k + b] = char((size >> (24 - 8 * b)) & 0xff);
    }
  }
}

// size of the `i`-th ICONDIRENTRY of an .ico
std::uint32_t icoEntrySize(const QByteArray& ico, int i)
{
  const auto* p =
      reinterpret_cast<const unsigned char*>(ico.constData()) + 6 + 16 * i + 8;
  return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
         (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

}  // namespace

TEST(PeIcon, OversizedImageIsSkipped)
{
  const QByteArray pe = readFile(fixture("icon.exe"));
  ASSERT_FALSE(pe.isEmpty());
  const auto original = details::readPeIcon(fixture("icon.exe"));
  ASSERT_TRUE(original.has_value());

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("big.exe");

  // the first image (16x16) declares 8192x8192: only the second one is left
  QByteArray one = pe;
  patchPngSize(one, 0, 8192);
  writeFile(path, one);
  const auto ico = details::readPeIcon(path);
  ASSERT_TRUE(ico.has_value());
  ASSERT_GE(ico->size(), 6 + 16);
  EXPECT_EQ(ico->left(6), QByteArray("\0\0\1\0\1\0", 6));
  EXPECT_EQ(ico->at(6), char(32));  // width of the remaining entry
  EXPECT_EQ(ico->size(), 6 + 16 + qsizetype(icoEntrySize(*ico, 0)));

  // both oversized: nothing
  QByteArray both = pe;
  patchPngSize(both, 0, 8192);
  patchPngSize(both, 1, 8192);
  writeFile(path, both);
  EXPECT_FALSE(details::readPeIcon(path).has_value());

  // zero is not a size either
  QByteArray zero = pe;
  patchPngSize(zero, 0, 0);
  patchPngSize(zero, 1, 0);
  writeFile(path, zero);
  EXPECT_FALSE(details::readPeIcon(path).has_value());
}

TEST(PeIcon, DeclaredSizeIsIgnored)
{
  QByteArray pe = readFile(fixture("icon.exe"));
  ASSERT_FALSE(pe.isEmpty());
  const auto original = details::readPeIcon(fixture("icon.exe"));
  ASSERT_TRUE(original.has_value());

  // GRPICONDIRENTRY of the 16x16 image: width, height, colours, reserved, planes (1),
  // bits (32), then dwBytesInRes
  const qsizetype entry = pe.indexOf(QByteArray("\x10\x10\0\0\1\0\x20\0", 8));
  ASSERT_GE(entry, 0);
  for (int b = 0; b < 4; ++b) {
    pe[entry + 8 + b] = char(0xff);
  }

  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("declared.exe");
  writeFile(path, pe);

  const auto ico = details::readPeIcon(path);
  ASSERT_TRUE(ico.has_value());
  EXPECT_EQ(*ico, *original);
  EXPECT_EQ(icoEntrySize(*ico, 0), icoEntrySize(*original, 0));
  EXPECT_LT(icoEntrySize(*ico, 0), 0x10000u);
}

// --- Steam -----------------------------------------------------------------------

TEST(Steam, FindsGameInLibrary)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv home("HOME", tmp.filePath("home"));

  const QString steam   = tmp.filePath("home/.local/share/Steam");
  const QString library = tmp.filePath("games/Steam Library");
  const QString game    = library + "/steamapps/common/Skyrim Special Edition";

  writeFile(steam + "/steamapps/libraryfolders.vdf",
            QString("\"libraryfolders\"\n{\n"
                    "\t\"0\"\n\t{\n\t\t\"path\"\t\t\"%1\"\n\t\t\"label\"\t\t\"\"\n"
                    "\t\t\"apps\"\n\t\t{\n\t\t\t\"228980\"\t\t\"123\"\n\t\t}\n\t}\n"
                    "\t\"1\"\n\t{\n\t\t\"path\"\t\t\"%2\"\n\t}\n}\n")
                .arg(steam, library)
                .toUtf8());
  writeFile(game + "/SkyrimSE.exe", "MZ");

  EXPECT_EQ(findSteam(), steam);
  EXPECT_EQ(findSteamGame("Skyrim Special Edition", "SkyrimSE.exe"), game);
  EXPECT_EQ(findSteamGame("Skyrim Special Edition", "Missing.exe"), "");
  EXPECT_EQ(findSteamGame("Fallout 4", ""), "");
}

TEST(Steam, NoSteamInstalled)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  ScopedEnv home("HOME", tmp.filePath("home"));

  EXPECT_EQ(findSteam(), "");
  EXPECT_EQ(findSteamGame("Skyrim Special Edition", "SkyrimSE.exe"), "");
}

// --- forEachLineInFile (inline in utility.h) ------------------------------------

TEST(Utility, ForEachLineInFile)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  const QString path = tmp.filePath("plugins.txt");
  writeFile(path, "a.esp\r\n  # comment\n\n  *b c.esm  \nlast");

  QStringList lines;
  ASSERT_TRUE(forEachLineInFile(path, [&](const QString& line) {
    lines.append(line);
  }));
  EXPECT_EQ(lines, QStringList({"a.esp", "*b c.esm", "last"}));

  EXPECT_FALSE(forEachLineInFile(tmp.filePath("missing.txt"), [](const QString&) {}));
}

TEST(Utility, ForEachLineInFileRefusesDirectory)
{
  QTemporaryDir tmp;
  ASSERT_TRUE(tmp.isValid());
  QDir().mkpath(tmp.filePath("folder"));

  bool called = false;
  EXPECT_FALSE(forEachLineInFile(tmp.filePath("folder"), [&](const QString&) {
    called = true;
  }));
  EXPECT_FALSE(called);
}

// --- errors ----------------------------------------------------------------------

TEST(Errors, UseErrno)
{
  const QString msg = QString::fromStdWString(formatSystemMessage(ENOENT));
  EXPECT_TRUE(msg.startsWith(QString::fromUtf8(std::strerror(ENOENT))))
      << msg.toStdString();
  EXPECT_EQ(windowsErrorString(ENOENT), msg);
  EXPECT_EQ(std::wstring(errorCodeName(ENOENT)), L"ENOENT");
  EXPECT_EQ(std::wstring(errorCodeName(EACCES)), L"EACCES");
}
