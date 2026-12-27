#include <gtest/gtest.h>

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QProcess>
#include <QString>
#include <QTimer>

#include <csignal>
#include <fstream>
#include <set>
#include <sstream>
#include <sys/types.h>
#include <sys/wait.h>
#include <uibase/log.h>
#include <unistd.h>
#include <vector>

#include "fusetest.h"
#include "linux/exitcodes_linux.h"
#include "linux/vfstimeouts_linux.h"
#include "shared/util.h"
#include "spawn.h"
#include "tempdir.h"
#include "vfsconnector.h"

namespace fs = std::filesystem;

namespace
{
QString q(const fs::path& p)
{
  return QString::fromStdString(p.string());
}

std::string readFile(const fs::path& p)
{
  std::ifstream in(p, std::ios::binary);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void writeFile(const fs::path& p, const std::string& content)
{
  std::ofstream out(p, std::ios::binary | std::ios::trunc);
  out << content;
}

bool mounted(const fs::path& p)
{
  const auto info = readFile("/proc/self/mountinfo");
  return info.find(" " + p.string() + " ") != std::string::npos;
}

std::set<std::string> list(const fs::path& dir)
{
  std::set<std::string> names;
  for (const auto& e : fs::recursive_directory_iterator(dir)) {
    names.insert(fs::relative(e.path(), dir).string());
  }
  return names;
}

// the environment of every test: its own state directory and, unless a test sets
// another one, the real helper
class VfsConnectorTest : public ::testing::Test
{
protected:
  void SetUp() override
  {
    m_oldState   = qgetenv("MO2_VFS_STATE_DIR");
    m_oldBinary  = qgetenv("MO2_VFS_BINARY");
    m_oldBridge  = qgetenv("MO2_VFS_BRIDGE");
    m_oldRecheck = qgetenv("MO2_VFS_RECHECK_MS");
    m_oldTimeout = qgetenv("MO2_VFS_TIMEOUT_MS");
    qputenv("MO2_VFS_BRIDGE", "direct");
    qputenv("MO2_VFS_STATE_DIR", QByteArray::fromStdString(m_state.path().string()));
  }

  void TearDown() override
  {
    restore("MO2_VFS_STATE_DIR", m_oldState);
    restore("MO2_VFS_BINARY", m_oldBinary);
    restore("MO2_VFS_BRIDGE", m_oldBridge);
    restore("MO2_VFS_RECHECK_MS", m_oldRecheck);
    restore("MO2_VFS_TIMEOUT_MS", m_oldTimeout);
  }

  // a shell script that is the helper
  void fakeHelper(const std::string& body)
  {
    const auto script = m_state.path() / "fake-mo2-vfs";
    {
      std::ofstream out(script);
      out << "#!/bin/sh\n" << body;
    }
    fs::permissions(script, fs::perms::owner_all);
    qputenv("MO2_VFS_BINARY", QByteArray::fromStdString(script.string()));
  }

  // data/ (original.esm), mods A and B, overwrite
  struct Layout
  {
    TempDir tmp;
    fs::path data, a, b, overwrite;

    Layout()
    {
      data      = tmp.path() / "data";
      a         = tmp.path() / "mods/A";
      b         = tmp.path() / "mods/B";
      overwrite = tmp.path() / "overwrite";
      tmp.createFile("data/original.esm");
      tmp.createFile("mods/A/a.esp");
      tmp.createFile("mods/A/textures/a.dds");
      tmp.createFile("mods/B/b.esp");
      fs::create_directories(overwrite);
    }

    MappingType mapping() const
    {
      return {Mapping{q(a), q(data), true, false}, Mapping{q(b), q(data), true, false},
              Mapping{q(overwrite), q(data), true, true}};
    }
  };

  TempDir m_state;

private:
  static void restore(const char* name, const QByteArray& value)
  {
    if (value.isNull()) {
      qunsetenv(name);
    } else {
      qputenv(name, value);
    }
  }

  QByteArray m_oldState, m_oldBinary, m_oldBridge, m_oldRecheck, m_oldTimeout;
};

// the fields after the command of /proc/<pid>/stat: state ppid pgrp session
struct ProcStat
{
  char state  = '?';
  int ppid    = 0;
  int pgrp    = 0;
  int session = 0;
};

ProcStat procStat(const fs::path& statFile)
{
  ProcStat st;
  const auto line  = readFile(statFile);
  const auto close = line.rfind(')');
  if (close != std::string::npos) {
    std::istringstream rest(line.substr(close + 2));
    rest >> st.state >> st.ppid >> st.pgrp >> st.session;
  }
  return st;
}

// the mo2-vfs child of this process (0 if none)
pid_t helperPid()
{
  for (const auto& e : fs::directory_iterator("/proc")) {
    const auto name = e.path().filename().string();
    if (name.find_first_not_of("0123456789") != std::string::npos) {
      continue;
    }
    if (readFile(e.path() / "stat").find("(mo2-vfs)") == std::string::npos) {
      continue;
    }
    const auto st = procStat(e.path() / "stat");
    if (st.ppid == ::getpid() && st.state != 'Z') {
      return std::stoi(name);
    }
  }
  return 0;
}

// runs the event loop for a while
void processEvents(int ms)
{
  QEventLoop loop;
  QTimer::singleShot(ms, &loop, &QEventLoop::quit);
  loop.exec();
}

// the messages logged while it exists
struct LogCapture
{
  std::vector<std::string> lines;

  LogCapture()
  {
    current = &lines;
    MOBase::log::getDefault().setCallback(&LogCapture::add);
  }

  ~LogCapture()
  {
    MOBase::log::getDefault().setCallback(nullptr);
    current = nullptr;
  }

  LogCapture(const LogCapture&)            = delete;
  LogCapture& operator=(const LogCapture&) = delete;

  static void add(MOBase::log::Entry e)
  {
    if (current != nullptr) {
      current->push_back(e.message);
    }
  }

  static inline std::vector<std::string>* current = nullptr;
};

// releases the mount of a test that failed before it
struct Release
{
  VfsConnector& vfs;
  ~Release()
  {
    try {
      vfs.releaseIfIdle();
    } catch (...) {
    }
  }
};
}  // namespace

TEST_F(VfsConnectorTest, LinuxName)
{
  fakeHelper("exit 0\n");
  EXPECT_EQ(createVfsConnector()->name(), "mo2-vfs");
}

TEST_F(VfsConnectorTest, UpdateMappingDoesNotMount)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();

  vfs->updateMapping(l.mapping());

  EXPECT_FALSE(vfs->isActive());
  EXPECT_FALSE(mounted(l.data));
  EXPECT_EQ(list(l.data), std::set<std::string>{"original.esm"});
}

TEST_F(VfsConnectorTest, ActivateMountsAndMergesMods)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  vfs->updateMapping(l.mapping());
  vfs->activate();

  EXPECT_TRUE(vfs->isActive());
  EXPECT_TRUE(mounted(l.data));
  EXPECT_EQ(list(l.data), (std::set<std::string>{"original.esm", "a.esp", "b.esp",
                                                 "textures", "textures/a.dds"}));

  // a file created in the data directory goes to overwrite
  {
    std::ofstream(l.data / "new.txt") << "x";
  }
  EXPECT_TRUE(fs::exists(l.overwrite / "new.txt"));

  vfs->releaseIfIdle();
  EXPECT_FALSE(vfs->isActive());
  EXPECT_FALSE(mounted(l.data));
}

// the mappings are disk paths: the ones built by OrganizerCore::fileMapping() and the
// ones given by plugins (local saves, file mappers) may contain backslashes, which are
// separators on Windows only
TEST_F(VfsConnectorTest, BackslashPathsWork)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  // the directory mappings are plain; the file ones join the relative path with '\'
  vfs->updateMapping({
      Mapping{q(l.a), q(l.data), true, false},
      Mapping{q(l.b) + "\\b.esp", q(l.data) + "\\renamed.esp", false, false},
      Mapping{q(l.overwrite), q(l.data), true, true},
  });
  vfs->activate();

  EXPECT_TRUE(vfs->isActive());
  EXPECT_TRUE(fs::exists(l.data / "a.esp"));
  EXPECT_TRUE(fs::exists(l.data / "textures/a.dds"));
  EXPECT_TRUE(fs::exists(l.data / "renamed.esp"));
}

TEST_F(VfsConnectorTest, ReleaseIfIdleUnmounts)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  vfs->updateMapping(l.mapping());
  vfs->activate();
  ASSERT_TRUE(mounted(l.data));

  vfs->releaseIfIdle();
  EXPECT_FALSE(vfs->isActive());
  EXPECT_FALSE(mounted(l.data));

  // and it can be mounted again
  vfs->activate();
  EXPECT_TRUE(mounted(l.data));
  vfs->releaseIfIdle();
  EXPECT_FALSE(mounted(l.data));
}

TEST_F(VfsConnectorTest, ActivateTwiceUpdates)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  vfs->updateMapping({Mapping{q(l.a), q(l.data), true, false}});
  vfs->activate();
  EXPECT_FALSE(fs::exists(l.data / "b.esp"));

  vfs->updateMapping({Mapping{q(l.a), q(l.data), true, false},
                      Mapping{q(l.b), q(l.data), true, false}});
  vfs->activate();
  EXPECT_TRUE(vfs->isActive());
  EXPECT_TRUE(fs::exists(l.data / "b.esp"));
}

TEST_F(VfsConnectorTest, SpawnWithoutMountRunsAndRecordsExitCode)
{
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  TempDir t;
  const auto out = t.path() / "out.txt";

  VfsSpawnRequest r;
  r.argv             = {"sh", "-c", "echo \"$MO2_T\" > '" + q(out) + "'; exit 7"};
  r.environment      = {"MO2_T=hello"};
  r.workingDirectory = q(t.path());
  const auto pid     = vfs->spawn(r);
  ASSERT_GT(pid, 0);

  const auto code = exitcodes::take(pid, std::chrono::seconds(5));
  ASSERT_TRUE(code);
  EXPECT_EQ(*code, 7);
  EXPECT_EQ(readFile(out), "hello\n");
  EXPECT_FALSE(vfs->isActive());
}

TEST_F(VfsConnectorTest, SpawnFailureIsException)
{
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  VfsSpawnRequest r;
  r.argv             = {"/nonexistent/umu-run"};
  r.workingDirectory = "/";
  try {
    vfs->spawn(r);
    FAIL() << "no exception";
  } catch (const std::runtime_error& e) {
    EXPECT_NE(std::string(e.what()).find("/nonexistent/umu-run"), std::string::npos)
        << e.what();
  }
}

TEST_F(VfsConnectorTest, KillEndsASpawnedProgram)
{
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  TempDir t;

  VfsSpawnRequest r;
  r.argv             = {"sleep", "60"};
  r.workingDirectory = q(t.path());
  const auto pid     = vfs->spawn(r);
  ASSERT_GT(pid, 0);

  vfs->kill(pid);

  const auto code = exitcodes::take(pid, std::chrono::seconds(5));
  ASSERT_TRUE(code);
  EXPECT_EQ(*code, 143);  // 128 + SIGTERM
}

TEST_F(VfsConnectorTest, KillOfAnEndedProgramThrows)
{
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  TempDir t;

  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = q(t.path());
  const auto pid     = vfs->spawn(r);
  ASSERT_TRUE(exitcodes::take(pid, std::chrono::seconds(5)));

  EXPECT_THROW(vfs->kill(pid), std::runtime_error);
}

TEST_F(VfsConnectorTest, KillWithoutHelperThrows)
{
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  EXPECT_THROW(vfs->kill(12345), std::runtime_error);
}

TEST_F(VfsConnectorTest, SpawnedProgramKeepsTheMountAndIsListed)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};
  vfs->updateMapping(l.mapping());
  vfs->activate();

  VfsSpawnRequest r;
  r.argv             = {"sh", "-c", "ls > ../seen.txt; sleep 0.5"};
  r.workingDirectory = q(l.data);
  const auto pid     = vfs->spawn(r);

  EXPECT_EQ(vfs->runningPrograms(), std::vector<qint64>{pid});
  vfs->releaseIfIdle();  // a spawned program counts as watched: nothing happens
  EXPECT_TRUE(vfs->isActive());

  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(5)));
  EXPECT_EQ(readFile(l.tmp.path() / "seen.txt"),
            "a.esp\nb.esp\noriginal.esm\ntextures\n");
  EXPECT_EQ(exitcodes::take(pid, std::chrono::seconds(2)), 0);
  EXPECT_TRUE(vfs->runningPrograms().empty());
}

// after an unlock the program still runs: waiting for the unmount would be useless;
// once it ended, the unmount follows and is worth waiting for
TEST_F(VfsConnectorTest, KeptByProgramsUntilTheyEnd)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  const auto vfs = createVfsConnector();
  EXPECT_FALSE(vfs->keptByPrograms());

  VfsSpawnRequest r;
  r.argv             = {"sleep", "60"};
  r.workingDirectory = "/";

  // not one that runs without the file system
  const auto unhooked = static_cast<pid_t>(vfs->spawn(r));
  ASSERT_GT(unhooked, 0);
  EXPECT_FALSE(vfs->keptByPrograms());

  vfs->updateMapping(l.mapping());
  vfs->activate();
  EXPECT_FALSE(vfs->keptByPrograms());

  const auto first  = static_cast<pid_t>(vfs->spawn(r));
  const auto second = static_cast<pid_t>(vfs->spawn(r));
  ASSERT_GT(first, 0);
  ASSERT_GT(second, 0);
  EXPECT_TRUE(vfs->keptByPrograms());

  ::kill(unhooked, SIGKILL);
  ::kill(first, SIGKILL);
  EXPECT_TRUE(exitcodes::take(first, std::chrono::seconds(3)).has_value());
  EXPECT_TRUE(vfs->keptByPrograms());  // the second one

  ::kill(second, SIGKILL);
  EXPECT_TRUE(exitcodes::take(second, std::chrono::seconds(3)).has_value());
  EXPECT_FALSE(vfs->keptByPrograms());
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(5)));
  EXPECT_FALSE(mounted(l.data));
}

// closing Mod Organizer while a program uses the file system: it doesn't wait for the
// helper, which goes on and unmounts by itself once the program ended
TEST_F(VfsConnectorTest, ClosingDoesNotWaitForARunningProgram)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  auto vfs = createVfsConnector();
  vfs->updateMapping(l.mapping());
  vfs->activate();

  VfsSpawnRequest r;
  r.argv             = {"sleep", "60"};
  r.workingDirectory = "/";
  const auto program = static_cast<pid_t>(vfs->spawn(r));
  ASSERT_GT(program, 0);
  const auto helper = helperPid();
  ASSERT_GT(helper, 0);

  QElapsedTimer elapsed;
  elapsed.start();
  vfs.reset();
  EXPECT_LT(elapsed.elapsed(), 1000);

  // longer than the helper takes to notice the end of its standard input
  processEvents(1200);
  EXPECT_EQ(::kill(program, 0), 0);
  EXPECT_TRUE(mounted(l.data));
  EXPECT_TRUE(fs::exists(l.data / "a.esp"));

  ::kill(program, SIGKILL);
  for (int i = 0; i < 50 && helperPid() == helper; ++i) {
    processEvents(100);
  }
  EXPECT_NE(helperPid(), helper);
  EXPECT_FALSE(mounted(l.data));
}

// closing it with the file system mounted for no program: unmounted before it returns
TEST_F(VfsConnectorTest, ClosingUnmountsWithoutPrograms)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  auto vfs = createVfsConnector();
  vfs->updateMapping(l.mapping());
  vfs->activate();
  ASSERT_TRUE(mounted(l.data));

  vfs.reset();
  EXPECT_FALSE(mounted(l.data));
}

TEST_F(VfsConnectorTest, ActivateAfterUpdateMappingUpdatesOnce)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  // counts the update requests by wrapping the real helper
  const auto log     = m_state.path() / "requests.log";
  const auto wrapper = m_state.path() / "wrapper.sh";
  {
    std::ofstream(wrapper) << "#!/bin/sh\n"
                           << "tee -a '" << log.string() << "' | '"
                           << vfsBinary().toStdString() << "' \"$@\"\n";
  }
  fs::permissions(wrapper, fs::perms::owner_all);
  qputenv("MO2_VFS_BINARY", QByteArray::fromStdString(wrapper.string()));

  const auto vfs = createVfsConnector();
  Release release{*vfs};
  vfs->updateMapping(l.mapping());
  vfs->activate();
  // the second Run: beforeRun() calls updateMapping() and then activate()
  vfs->updateMapping(l.mapping());
  vfs->activate();

  const auto requests = readFile(log);
  std::size_t updates = 0;
  for (auto p = requests.find("\"op\":\"update\""); p != std::string::npos;
       p      = requests.find("\"op\":\"update\"", p + 1)) {
    ++updates;
  }
  EXPECT_EQ(updates, 1u) << requests;
}

TEST_F(VfsConnectorTest, AutoDeactivatesWhenGroupEnds)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  int called = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  vfs->updateMapping(l.mapping());
  vfs->activate();
  ASSERT_TRUE(vfs->isActive());

  // a program in a group of its own (spawn.h is shadowed by the one of the
  // application, so no posix_spawn)
  const pid_t pid = ::fork();
  ASSERT_GE(pid, 0);
  if (pid == 0) {
    ::setpgid(0, 0);
    ::execlp("sleep", "sleep", "1", nullptr);
    ::_exit(127);
  }
  ::setpgid(pid, pid);

  vfs->watchProcessGroup(pid);

  // not released while a group is watched
  vfs->releaseIfIdle();
  EXPECT_TRUE(vfs->isActive());

  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(5)));
  EXPECT_FALSE(vfs->isActive());
  EXPECT_FALSE(mounted(l.data));

  // the callback is queued
  QEventLoop loop;
  QTimer::singleShot(100, &loop, &QEventLoop::quit);
  loop.exec();
  EXPECT_EQ(called, 1);

  int status = 0;
  ::waitpid(pid, &status, 0);
}

// what ProcessRunner::run() does on Linux, without the rest of the application: mount,
// start the program with spawn::startBinary() (in a group of its own), watch its group;
// the program sees the mods and the file system goes away when it ends
TEST_F(VfsConnectorTest, StartedProgramSeesTheMods)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  const auto out    = l.tmp.path() / "out.txt";
  const auto script = l.tmp.path() / "tool.sh";
  {
    std::ofstream s(script);
    s << "#!/bin/sh\nls > \"$1\"\nsleep 0.3\n";
  }
  fs::permissions(script, fs::perms::owner_all);

  vfs->updateMapping(l.mapping());
  vfs->activate();
  ASSERT_TRUE(vfs->isActive());

  spawn::SpawnParameters sp;
  sp.binary           = QFileInfo(q(script));
  sp.arguments        = "\"" + q(out) + "\"";
  sp.currentDirectory = QDir(q(l.data));

  const HANDLE h = spawn::startBinary(nullptr, sp);
  ASSERT_NE(h, INVALID_HANDLE_VALUE);
  const auto pid = static_cast<pid_t>(reinterpret_cast<std::intptr_t>(h));

  vfs->watchProcessGroup(pid);

  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(5)));
  EXPECT_FALSE(mounted(l.data));

  int status = 0;
  ASSERT_EQ(::waitpid(pid, &status, 0), pid);
  EXPECT_EQ(WEXITSTATUS(status), 0);

  // the working directory is the mounted data directory
  EXPECT_EQ(readFile(out), "a.esp\nb.esp\noriginal.esm\ntextures\n");
}

TEST_F(VfsConnectorTest, UpdateMappingWhileActiveUpdates)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  vfs->updateMapping({Mapping{q(l.a), q(l.data), true, false}});
  vfs->activate();
  EXPECT_FALSE(fs::exists(l.data / "b.esp"));

  // no activate(): the mounted file system follows
  vfs->updateMapping({Mapping{q(l.a), q(l.data), true, false},
                      Mapping{q(l.b), q(l.data), true, false}});
  EXPECT_TRUE(vfs->isActive());
  EXPECT_TRUE(fs::exists(l.data / "b.esp"));
}

TEST_F(VfsConnectorTest, NestedRequestThrows)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  vfs->updateMapping(l.mapping());
  vfs->activate();

  // an event processed while the update waits for its reply
  bool threw = false, ran = false;
  QTimer::singleShot(0, [&] {
    ran = true;
    try {
      vfs->activate();
    } catch (const std::runtime_error& e) {
      threw = std::string(e.what()).find("already in progress") != std::string::npos;
    }
  });

  vfs->updateMapping(l.mapping());

  EXPECT_TRUE(ran);
  EXPECT_TRUE(threw);
  EXPECT_TRUE(vfs->isActive());
}

TEST_F(VfsConnectorTest, CallbackOfOldDeactivationDoesNotFire)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  int called = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  vfs->updateMapping(l.mapping());
  vfs->activate();
  vfs->releaseIfIdle();  // callback queued
  vfs->activate();       // active again before it is delivered

  QEventLoop loop;
  QTimer::singleShot(100, &loop, &QEventLoop::quit);
  loop.exec();
  EXPECT_EQ(called, 0);
  EXPECT_TRUE(vfs->isActive());

  vfs->releaseIfIdle();
  QTimer::singleShot(100, &loop, &QEventLoop::quit);
  loop.exec();
  EXPECT_EQ(called, 1);
}

TEST_F(VfsConnectorTest, UpdateTimeoutDeactivatesAndRemounts)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  const auto real = vfsBinary();  // before the fake replaces it

  // answers the mount and never the update
  const auto pidFile = m_state.path() / "fake.pid";
  fakeHelper("[ \"$1\" = \"--cleanup\" ] && exit 0\n"
             "echo $$ > '" +
             pidFile.string() +
             "'\n"
             "echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"ready\",\"roots\":[]}'\n"
             "read line\n"
             "read line\n");
  qputenv("MO2_VFS_TIMEOUT_MS", "300");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  vfs->updateMapping(l.mapping());
  vfs->activate();
  ASSERT_TRUE(vfs->isActive());

  vfs->updateMapping(l.mapping());  // the update times out (and is only logged)
  EXPECT_FALSE(vfs->isActive());

  // no program is watched: the hung helper was killed (and reaped)
  const auto fakePid = std::stoi(readFile(pidFile));
  EXPECT_NE(::kill(fakePid, 0), 0);

  // the helper that stopped answering lost the file system
  EXPECT_TRUE(vfs->takeLostReason().contains("did not reply"));

  QEventLoop loop;
  QTimer::singleShot(100, &loop, &QEventLoop::quit);
  loop.exec();
  EXPECT_EQ(called, 1);

  // the next activation starts a new helper, which gets a mount
  qunsetenv("MO2_VFS_TIMEOUT_MS");
  qputenv("MO2_VFS_BINARY", real.toUtf8());
  Release release{*vfs};
  vfs->activate();
  EXPECT_TRUE(vfs->isActive());
  EXPECT_TRUE(mounted(l.data));
}

TEST_F(VfsConnectorTest, ActivateErrorIsException)
{
  fakeHelper("echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"error\",\"code\":\"mount_busy\","
             "\"message\":\"busy\",\"path\":\"/x\"}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  vfs->updateMapping({Mapping{"/a", "/b", true, false}});

  try {
    vfs->activate();
    FAIL() << "activate() did not throw";
  } catch (const std::runtime_error& e) {
    const std::string what = e.what();
    EXPECT_NE(what.find("busy"), std::string::npos) << what;
    EXPECT_NE(what.find("/x"), std::string::npos) << what;
  }
  EXPECT_FALSE(vfs->isActive());
}

// an update that failed in updateMapping() must not make activate() skip its own
TEST_F(VfsConnectorTest, ActivateUpdatesAgainAfterFailedUpdateMapping)
{
  fakeHelper("[ \"$1\" = \"--cleanup\" ] && exit 0\n"
             "[ \"$1\" = \"--list-mounts\" ] && exit 0\n"
             "echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"ready\",\"roots\":[]}'\n"
             "read line\n"
             "echo '{\"event\":\"updated\"}'\n"
             "read line\n"
             "echo '{\"event\":\"error\",\"code\":\"bad_request\","
             "\"message\":\"nope\",\"path\":null}'\n"
             "read line\n"
             "echo '{\"event\":\"error\",\"code\":\"bad_request\","
             "\"message\":\"still nope\",\"path\":null}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  vfs->updateMapping({Mapping{"/a", "/b", true, false}});
  vfs->activate();  // mount

  vfs->updateMapping({Mapping{"/a", "/b", true, false}});  // updated
  vfs->updateMapping({Mapping{"/a", "/b", true, false}});  // error, logged

  try {
    vfs->activate();
    FAIL() << "activate() did not send its own update";
  } catch (const std::runtime_error& e) {
    EXPECT_EQ(std::string(e.what()), "still nope");
  }
}

TEST_F(VfsConnectorTest, SpawnWithoutPidIsException)
{
  fakeHelper("echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"spawned\"}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = "/";
  EXPECT_THROW(vfs->spawn(r), std::runtime_error);
}

TEST_F(VfsConnectorTest, ErrorWithoutPath)
{
  fakeHelper("echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"error\",\"code\":\"bad_request\","
             "\"message\":\"nope\",\"path\":null}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  try {
    vfs->activate();
    FAIL() << "activate() did not throw";
  } catch (const std::runtime_error& e) {
    EXPECT_EQ(std::string(e.what()), "nope");
  }
}

TEST_F(VfsConnectorTest, MissingBinaryIsException)
{
  qputenv("MO2_VFS_BINARY", "/nonexistent/mo2-vfs");
  const auto vfs = createVfsConnector();

  try {
    vfs->activate();
    FAIL() << "activate() did not throw";
  } catch (const std::runtime_error& e) {
    EXPECT_NE(std::string(e.what()).find("/nonexistent/mo2-vfs"), std::string::npos)
        << e.what();
  }
  EXPECT_FALSE(vfs->isActive());
}

TEST_F(VfsConnectorTest, HelperThatDiesWithoutHelloIsException)
{
  fakeHelper("echo 'boom' >&2\nexit 3\n");

  const auto vfs = createVfsConnector();
  try {
    vfs->activate();
    FAIL() << "activate() did not throw";
  } catch (const std::runtime_error& e) {
    const std::string what = e.what();
    EXPECT_NE(what.find("boom"), std::string::npos) << what;
  }
}

TEST_F(VfsConnectorTest, HelperCrashDeactivates)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  int called = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  vfs->updateMapping(l.mapping());
  vfs->activate();
  ASSERT_TRUE(vfs->isActive());

  const pid_t helper = helperPid();
  ASSERT_GT(helper, 0);

  // nothing was lost yet
  EXPECT_TRUE(vfs->takeLostReason().isEmpty());

  ::kill(helper, SIGKILL);

  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(5)));
  EXPECT_FALSE(vfs->isActive());

  // the dead mount (ENOTCONN) was cleaned up before the deactivation: the refresh that
  // follows sees the original files
  EXPECT_FALSE(mounted(l.data));
  EXPECT_EQ(list(l.data), std::set<std::string>{"original.esm"});

  QEventLoop loop;
  QTimer::singleShot(100, &loop, &QEventLoop::quit);
  loop.exec();
  EXPECT_EQ(called, 1);

  // why the file system stopped, for the user at the end of the run; once
  const auto reason = vfs->takeLostReason();
  EXPECT_TRUE(reason.contains("mo2-vfs ended")) << reason.toStdString();
  EXPECT_TRUE(vfs->takeLostReason().isEmpty());

  // the next activation starts a new helper (after cleaning up the dead mount)
  vfs->activate();
  EXPECT_TRUE(vfs->isActive());
  EXPECT_TRUE(fs::exists(l.data / "a.esp"));

  vfs->releaseIfIdle();
  EXPECT_FALSE(mounted(l.data));

  // a normal unmount is not a loss
  EXPECT_TRUE(vfs->takeLostReason().isEmpty());
}

// the game is running when the helper dies: the dead mount is cleaned up all the same
TEST_F(VfsConnectorTest, HelperCrashWithWatchedGroupCleansUp)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  vfs->updateMapping(l.mapping());
  vfs->activate();
  ASSERT_TRUE(vfs->isActive());

  const pid_t pid = ::fork();
  ASSERT_GE(pid, 0);
  if (pid == 0) {
    ::setpgid(0, 0);
    ::execlp("sleep", "sleep", "3", nullptr);
    ::_exit(127);
  }
  ::setpgid(pid, pid);
  vfs->watchProcessGroup(pid);

  const pid_t helper = helperPid();
  ASSERT_GT(helper, 0);
  ::kill(helper, SIGKILL);

  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(5)));
  EXPECT_FALSE(mounted(l.data));
  EXPECT_EQ(list(l.data), std::set<std::string>{"original.esm"});
  EXPECT_TRUE(vfs->takeLostReason().contains("mo2-vfs ended"));

  ::kill(pid, SIGKILL);
  int status = 0;
  ::waitpid(pid, &status, 0);
}

// after an unlock nothing waits for the program any more: the connector says by itself
// that the file system was lost
TEST_F(VfsConnectorTest, LossCallsBackOnce)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  const auto vfs = createVfsConnector();
  Release release{*vfs};
  QStringList reasons;
  vfs->setLostCallback([&] {
    reasons.push_back(vfs->takeLostReason());
  });

  // an unmount that was asked for is not a loss
  vfs->updateMapping(l.mapping());
  vfs->activate();
  vfs->releaseIfIdle();
  processEvents(200);
  EXPECT_TRUE(reasons.isEmpty());

  vfs->activate();
  VfsSpawnRequest r;
  r.argv             = {"sleep", "60"};
  r.workingDirectory = "/";
  const auto program = static_cast<pid_t>(vfs->spawn(r));
  ASSERT_GT(program, 0);

  const auto helper = helperPid();
  ASSERT_GT(helper, 0);
  ::kill(helper, SIGKILL);
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(5)));
  processEvents(200);
  ::kill(program, SIGKILL);

  ASSERT_EQ(reasons.size(), 1);
  EXPECT_TRUE(reasons[0].contains("mo2-vfs ended")) << reasons[0].toStdString();
}

// the helper ended with its mount left behind, then an unhooked Run started a new
// helper (spawn()): the next activation still cleans up the left mount first and, as it
// can't be unmounted, fails instead of mounting over it
TEST_F(VfsConnectorTest, SpawnAfterLostHelperKeepsTheLeftMountGuard)
{
  const auto count    = m_state.path() / "count";
  const auto requests = m_state.path() / "requests.log";
  fakeHelper(R"([ "$1" = "--cleanup" ] && exit 0
if [ "$1" = "--list-mounts" ]; then echo '{"roots":["/x/Data"]}'; exit 0; fi
n=$(( $(cat ')" +
             count.string() + R"(' 2>/dev/null || echo 0) + 1 ))
echo $n > ')" +
             count.string() + R"('
echo '{"event":"hello","version":"0"}'
if [ $n = 1 ]; then
  read line
  echo '{"event":"ready","roots":["/x/Data"]}'
  read line
  echo '{"event":"spawned","pid":1111}'
  sleep 0.2
  exit 1
fi
while read line; do
  echo "$line" >> ')" +
             requests.string() + R"('
  case "$line" in
    *'"op":"spawn"'*) echo '{"event":"spawned","pid":4242}' ;;
    *) echo '{"event":"ready","roots":["/x/Data"]}' ;;
  esac
done
)");

  const auto vfs = createVfsConnector();
  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = "/";

  // a hooked Run
  vfs->activate();
  EXPECT_EQ(vfs->spawn(r), 1111);

  // the helper ends and its mount can't be unmounted
  processEvents(600);
  ASSERT_TRUE(vfs->isActive());
  ASSERT_TRUE(vfs->staleMounts().contains("/x/Data"));

  // an unhooked Run starts a new helper
  EXPECT_EQ(vfs->spawn(r), 4242);
  EXPECT_TRUE(vfs->isActive());

  // a hooked Run
  try {
    vfs->activate();
    FAIL() << "activate() mounted over the left mount";
  } catch (const std::runtime_error& e) {
    EXPECT_NE(std::string(e.what()).find("still mounted"), std::string::npos)
        << e.what();
  }
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(readFile(requests).find("\"op\":\"mount\""), std::string::npos)
      << readFile(requests);
}

// the mount table can't be read after the helper ended: its mount counts as still
// mounted (the refresh must not walk a mount that may still be there)
TEST_F(VfsConnectorTest, UnreadableMountTableKeepsTheMount)
{
  fakeHelper(R"([ "$1" = "--cleanup" ] && exit 0
[ "$1" = "--list-mounts" ] && exit 1
echo '{"event":"hello","version":"0"}'
read line
echo '{"event":"ready","roots":["/x/Data"]}'
sleep 0.2
exit 1
)");
  qputenv("MO2_VFS_RECHECK_MS", "100");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  vfs->activate();
  ASSERT_TRUE(vfs->isActive());

  EXPECT_FALSE(vfs->waitInactive(std::chrono::seconds(1)));
  processEvents(100);
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(called, 0);
  EXPECT_TRUE(vfs->staleMounts().contains("/x/Data"));

  // rechecked a few times: the table still can't be read
  processEvents(500);
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(called, 0);
  const auto reason = vfs->takeLostReason();
  EXPECT_TRUE(reason.contains("mount table")) << reason.toStdString();

  // still unknown: not mounted over
  EXPECT_THROW(vfs->activate(), std::runtime_error);
  EXPECT_TRUE(vfs->isActive());
}

// a helper that ends with its mount on one root, which stays in the mount table until
// the test empties `table` (the --list-mounts of the fake prints it)
static std::string endingHelperScript(const fs::path& table, const fs::path& listed)
{
  return R"([ "$1" = "--cleanup" ] && exit 0
if [ "$1" = "--list-mounts" ]; then echo x >> ')" +
         listed.string() + R"('; cat ')" + table.string() + R"('; exit 0; fi
echo '{"event":"hello","version":"0"}'
read line
echo '{"event":"ready","roots":["/x/Data"]}'
sleep 0.2
exit 1
)";
}

// the helper ended and its mount could not be unmounted: the mount table is checked
// again on a timer, and once the root is gone the file system is inactive and the
// deferred refresh is called back, once; the recheck stops then
TEST_F(VfsConnectorTest, RecheckClearsALeftMountOnceItIsGone)
{
  const auto table  = m_state.path() / "mounts.json";
  const auto listed = m_state.path() / "listed";
  writeFile(table, R"({"roots":["/x/Data"]})");
  fakeHelper(endingHelperScript(table, listed));
  qputenv("MO2_VFS_RECHECK_MS", "100");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  vfs->activate();
  processEvents(600);  // the helper ends; its root is still listed
  ASSERT_TRUE(vfs->isActive());
  ASSERT_TRUE(vfs->staleMounts().contains("/x/Data"));

  processEvents(400);  // rechecked: still mounted
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(called, 0);

  writeFile(table, R"({"roots":[]})");
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(3)));
  processEvents(100);
  EXPECT_EQ(called, 1);

  // no more rechecks
  const auto runs = readFile(listed).size();
  processEvents(400);
  EXPECT_EQ(readFile(listed).size(), runs);
}

// closing Mod Organizer while a recheck runs: the process is killed, and nothing is
// called on the destroyed connector
TEST_F(VfsConnectorTest, DestroyedWhileRecheckingDoesNotCrash)
{
  const auto table  = m_state.path() / "mounts.json";
  const auto listed = m_state.path() / "listed";
  writeFile(table, R"({"roots":["/x/Data"]})");
  fakeHelper(R"([ "$1" = "--cleanup" ] && exit 0
if [ "$1" = "--list-mounts" ]; then echo x >> ')" +
             listed.string() + R"('; sleep 5; exit 0; fi
echo '{"event":"hello","version":"0"}'
read line
echo '{"event":"ready","roots":["/x/Data"]}'
sleep 0.2
exit 1
)");
  qputenv("MO2_VFS_RECHECK_MS", "100");

  int called = 0;
  {
    auto vfs = createVfsConnector();
    vfs->setDeactivatedCallback([&] {
      ++called;
    });
    vfs->activate();
    // the helper ends; cleanupLeftMounts() runs the slow --list-mounts once, then a
    // recheck starts it again
    processEvents(600);
    for (int i = 0; i < 100 && readFile(listed).size() < 4; ++i) {
      processEvents(100);
    }
    ASSERT_GE(readFile(listed).size(), 4u);  // two runs: "x\n" each
  }
  processEvents(200);
  EXPECT_EQ(called, 0);
}

// the first helper mounts /x/Data, starts a program (pid 1111) and then stops answering
// (exec sleep: alive, never reads again; with `recovers`, it reads the next request
// without answering it, and once the file `dir`/recover exists it reports that it
// unmounted, then never reads again); the next ones answer every request. The mount
// table is the file mounts.json of `dir`, the number of helpers started is in
// `dir`/count and the pid of the first one in `dir`/fake.pid. `dir`/requests.log gets
// a line for each `--cleanup` ("cleanup none" before the first helper started,
// "cleanup alive" while it runs, "cleanup dead" once it is gone) and one for each
// mount request to the next helpers ("mount")
static std::string hungHelperScript(const fs::path& dir, bool recovers = false)
{
  const auto table    = (dir / "mounts.json").string();
  const auto count    = (dir / "count").string();
  const auto pid      = (dir / "fake.pid").string();
  const auto requests = (dir / "requests.log").string();
  const auto recover  = (dir / "recover").string();

  // what the first helper does after the spawn, before it stops reading
  const std::string recovery = recovers ? R"(  read line
  while [ ! -e ')" + recover +
                                              R"(' ]; do sleep 0.05; done
  echo '{"event":"unmounted"}'
)"
                                        : "";

  return R"(if [ "$1" = "--cleanup" ]; then
  if [ ! -e ')" +
         pid + R"(' ]; then s=none
  elif kill -0 $(cat ')" +
         pid + R"(') 2>/dev/null; then s=alive
  else s=dead; fi
  echo "cleanup $s" >> ')" +
         requests + R"('
  exit 0
fi
if [ "$1" = "--list-mounts" ]; then cat ')" +
         table + R"('; exit 0; fi
n=$(( $(cat ')" +
         count + R"(' 2>/dev/null || echo 0) + 1 ))
echo $n > ')" +
         count + R"('
echo '{"event":"hello","version":"0"}'
if [ $n = 1 ]; then
  echo $$ > ')" +
         pid + R"('
  read line
  echo '{"event":"ready","roots":["/x/Data"]}'
  read line
  echo '{"event":"spawned","pid":1111}'
)" + recovery +
         R"(  exec sleep 30
fi
while read line; do
  case "$line" in *'"op":"mount"'*) echo mount >> ')" +
         requests + R"(' ;; esac
  echo '{"event":"ready","roots":["/x/Data"]}'
done
)";
}

// a `--cleanup` ran after the hung helper was gone and before the next mount: the one
// that ran while it was alive left its state file, which a later cleanup would take
// for the state of a dead helper and so unmount its roots under the new mount
static void expectCleanupAfterTheKillBeforeTheMount(const fs::path& dir)
{
  const auto log   = readFile(dir / "requests.log");
  const auto mount = log.find("mount\n");
  ASSERT_NE(mount, std::string::npos) << log;
  EXPECT_NE(log.rfind("cleanup dead\n", mount), std::string::npos) << log;
}

// mo2-vfs stops answering while a program it started uses the mount: it is not killed,
// and its root counts as still mounted, so that the deferred refresh doesn't walk a
// hung mount; once the mount table no longer lists it, the hung helper is killed, the
// file system is inactive and the refresh is called back; the next activation gets a
// new helper
TEST_F(VfsConnectorTest, HungHelperWithAProgramKeepsTheMountUntilItIsGone)
{
  writeFile(m_state.path() / "mounts.json", R"({"roots":["/x/Data"]})");
  fakeHelper(hungHelperScript(m_state.path()));
  qputenv("MO2_VFS_TIMEOUT_MS", "300");
  qputenv("MO2_VFS_RECHECK_MS", "100");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = "/";

  vfs->activate();
  EXPECT_EQ(vfs->spawn(r), 1111);

  vfs->updateMapping({});  // the update times out (and is only logged)

  const auto fakePid = std::stoi(readFile(m_state.path() / "fake.pid"));
  processEvents(400);
  EXPECT_EQ(::kill(fakePid, 0), 0);  // not killed
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(called, 0);
  EXPECT_TRUE(vfs->staleMounts().contains("/x/Data"));
  const auto reason = vfs->takeLostReason();
  EXPECT_TRUE(reason.contains("did not reply")) << reason.toStdString();

  // the mount is gone
  writeFile(m_state.path() / "mounts.json", R"({"roots":[]})");
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(3)));
  processEvents(100);
  EXPECT_EQ(called, 1);
  EXPECT_NE(::kill(fakePid, 0), 0);  // killed and reaped

  vfs->activate();
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(readFile(m_state.path() / "count"), "2\n");
  expectCleanupAfterTheKillBeforeTheMount(m_state.path());
}

// a reason that was already taken is not told again
TEST_F(VfsConnectorTest, TakenLossDoesNotCallBack)
{
  writeFile(m_state.path() / "mounts.json", R"({"roots":["/x/Data"]})");
  fakeHelper(hungHelperScript(m_state.path()));
  qputenv("MO2_VFS_TIMEOUT_MS", "300");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setLostCallback([&] {
    ++called;
  });

  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = "/";
  vfs->activate();
  EXPECT_EQ(vfs->spawn(r), 1111);

  EXPECT_THROW(vfs->checkResponsive(), std::runtime_error);  // takes it
  processEvents(200);
  EXPECT_EQ(called, 0);

  writeFile(m_state.path() / "mounts.json", R"({"roots":[]})");
  vfs->activate();  // ends the hung helper
}

// before a run, plugins look at paths that may be inside the mount (__MO_Saves): with a
// helper that doesn't answer that would block for ever, so the run must be refused
// first
TEST_F(VfsConnectorTest, CheckResponsiveFindsAStoppedHelper)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  qputenv("MO2_VFS_TIMEOUT_MS", "500");
  qputenv("MO2_VFS_RECHECK_MS", "100");

  const auto vfs = createVfsConnector();
  EXPECT_NO_THROW(vfs->checkResponsive());  // nothing is mounted

  vfs->updateMapping(l.mapping());
  vfs->activate();

  VfsSpawnRequest r;
  r.argv             = {"sleep", "60"};
  r.workingDirectory = "/";
  const auto program = static_cast<pid_t>(vfs->spawn(r));
  ASSERT_GT(program, 0);
  EXPECT_NO_THROW(vfs->checkResponsive());

  const auto helper = helperPid();
  ASSERT_GT(helper, 0);
  ASSERT_EQ(::kill(helper, SIGSTOP), 0);

  // also the second time, when the file system is already known to be lost
  for (int i = 0; i < 2; ++i) {
    QElapsedTimer elapsed;
    elapsed.start();
    EXPECT_THROW(vfs->checkResponsive(), std::runtime_error);
    EXPECT_LT(elapsed.elapsed(), 5000);
    EXPECT_TRUE(vfs->isActive());
  }

  // told by the exception
  EXPECT_TRUE(vfs->takeLostReason().isEmpty());

  // the helper goes on and unmounts once the program ended
  ::kill(helper, SIGCONT);
  ::kill(program, SIGKILL);
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(10)));
  EXPECT_FALSE(mounted(l.data));
  EXPECT_NO_THROW(vfs->checkResponsive());
}

// a hooked Run while the hung helper's root is still mounted fails and keeps the hung
// helper (a program may be using its mount); once the root is gone (before any
// recheck), the next activation kills it and mounts with a new helper
TEST_F(VfsConnectorTest, ActivateKillsTheHungHelperOnlyOnceItsMountIsGone)
{
  writeFile(m_state.path() / "mounts.json", R"({"roots":["/x/Data"]})");
  fakeHelper(hungHelperScript(m_state.path()));
  qputenv("MO2_VFS_TIMEOUT_MS", "300");  // no recheck runs: its default is 5 s

  const auto vfs = createVfsConnector();

  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = "/";

  vfs->activate();
  EXPECT_EQ(vfs->spawn(r), 1111);
  vfs->updateMapping({});  // times out

  const auto fakePid = std::stoi(readFile(m_state.path() / "fake.pid"));

  try {
    vfs->activate();
    FAIL() << "activate() mounted over the mount of the hung helper";
  } catch (const std::runtime_error& e) {
    EXPECT_NE(std::string(e.what()).find("still mounted"), std::string::npos)
        << e.what();
  }
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(::kill(fakePid, 0), 0);  // kept

  writeFile(m_state.path() / "mounts.json", R"({"roots":[]})");
  vfs->activate();
  EXPECT_TRUE(vfs->isActive());
  EXPECT_NE(::kill(fakePid, 0), 0);  // killed and reaped
  EXPECT_EQ(readFile(m_state.path() / "count"), "2\n");
  expectCleanupAfterTheKillBeforeTheMount(m_state.path());
}

// the hung helper recovers and unmounts (its `unmounted` event): the file system is
// inactive and the deferred refresh is called back; the next activation kills the
// helper, which can't be used any more (a request timed out), without taking its end
// for a loss, and mounts with a new one
TEST_F(VfsConnectorTest, RecoveredHungHelperIsReplacedByTheNextActivation)
{
  writeFile(m_state.path() / "mounts.json", R"({"roots":["/x/Data"]})");
  fakeHelper(hungHelperScript(m_state.path(), true));
  qputenv("MO2_VFS_TIMEOUT_MS", "300");  // no recheck runs: its default is 5 s

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = "/";

  vfs->activate();
  EXPECT_EQ(vfs->spawn(r), 1111);
  vfs->updateMapping({});  // times out

  const auto fakePid = std::stoi(readFile(m_state.path() / "fake.pid"));
  processEvents(100);
  ASSERT_TRUE(vfs->isActive());
  EXPECT_EQ(called, 0);
  vfs->takeLostReason();

  // it recovers and unmounts
  writeFile(m_state.path() / "mounts.json", R"({"roots":[]})");
  writeFile(m_state.path() / "recover", "");
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(3)));
  processEvents(100);
  EXPECT_EQ(called, 1);
  EXPECT_EQ(::kill(fakePid, 0), 0);  // not killed yet

  LogCapture logs;
  vfs->activate();
  EXPECT_TRUE(vfs->isActive());
  EXPECT_NE(::kill(fakePid, 0), 0);  // killed and reaped
  EXPECT_EQ(readFile(m_state.path() / "count"), "2\n");
  expectCleanupAfterTheKillBeforeTheMount(m_state.path());

  // killing it is not a loss
  for (const auto& line : logs.lines) {
    EXPECT_EQ(line.find("mo2-vfs ended"), std::string::npos) << line;
  }
  EXPECT_TRUE(vfs->takeLostReason().isEmpty());
}

// a helper that ends with its mount on /x/Data, which stays in the mount table until
// the test empties `dir`/mounts.json; the next helpers answer every request. Each
// `--cleanup` takes a while and adds "cleanup start" and "cleanup end" to
// `dir`/requests.log, and each mount request to the next helpers adds "mount"
static std::string slowCleanupHelperScript(const fs::path& dir)
{
  const auto table    = (dir / "mounts.json").string();
  const auto count    = (dir / "count").string();
  const auto requests = (dir / "requests.log").string();
  return R"(if [ "$1" = "--cleanup" ]; then
  echo "cleanup start" >> ')" +
         requests + R"('
  sleep 0.4
  echo "cleanup end" >> ')" +
         requests + R"('
  exit 0
fi
if [ "$1" = "--list-mounts" ]; then cat ')" +
         table + R"('; exit 0; fi
n=$(( $(cat ')" +
         count + R"(' 2>/dev/null || echo 0) + 1 ))
echo $n > ')" +
         count + R"('
echo '{"event":"hello","version":"0"}'
if [ $n = 1 ]; then
  read line
  echo '{"event":"ready","roots":["/x/Data"]}'
  sleep 0.2
  exit 1
fi
while read line; do
  case "$line" in *'"op":"mount"'*) echo mount >> ')" +
         requests + R"(' ;; esac
  echo '{"event":"ready","roots":["/x/Data"]}'
done
)";
}

// the number of `--cleanup` runs of slowCleanupHelperScript() that have started and not
// ended yet, at the end of `log`
static int runningCleanups(const std::string& log)
{
  int running = 0;
  std::istringstream in(log);
  for (std::string line; std::getline(in, line);) {
    if (line == "cleanup start") {
      ++running;
    } else if (line == "cleanup end") {
      --running;
    }
  }
  return running;
}

// an activation while a recheck runs its `--cleanup`: the recheck ends first (and its
// callbacks run), so that its cleanup never runs next to the one of the activation nor
// next to the new mount of the same root
TEST_F(VfsConnectorTest, ActivateWaitsForARunningRecheck)
{
  const auto requests = m_state.path() / "requests.log";
  writeFile(m_state.path() / "mounts.json", R"({"roots":["/x/Data"]})");
  fakeHelper(slowCleanupHelperScript(m_state.path()));
  qputenv("MO2_VFS_RECHECK_MS", "100");

  const auto vfs = createVfsConnector();
  vfs->activate();
  processEvents(600);  // the helper ends; its root is still listed
  ASSERT_TRUE(vfs->isActive());

  // the root is gone; a recheck is running its cleanup
  writeFile(m_state.path() / "mounts.json", R"({"roots":[]})");
  for (int i = 0; i < 300 && runningCleanups(readFile(requests)) == 0; ++i) {
    processEvents(10);
  }
  ASSERT_EQ(runningCleanups(readFile(requests)), 1) << readFile(requests);

  vfs->activate();
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(readFile(m_state.path() / "count"), "2\n");

  // at most one cleanup at a time, and none during the mount
  const auto log = readFile(requests);
  std::istringstream in(log);
  int running = 0;
  for (std::string line; std::getline(in, line);) {
    if (line == "cleanup start") {
      ++running;
      EXPECT_EQ(running, 1) << log;
    } else if (line == "cleanup end") {
      --running;
    } else if (line == "mount") {
      EXPECT_EQ(running, 0) << log;
    }
  }
  EXPECT_NE(log.find("mount\n"), std::string::npos) << log;
}

// the helper ended between activate() and spawn(): the program is not started without
// the virtual file system (it would see and write the real data directory)
TEST_F(VfsConnectorTest, HelperLostBeforeSpawnIsException)
{
  const auto count = m_state.path() / "count";
  fakeHelper(R"([ "$1" = "--cleanup" ] && exit 0
if [ "$1" = "--list-mounts" ]; then echo '{"roots":[]}'; exit 0; fi
n=$(( $(cat ')" +
             count.string() + R"(' 2>/dev/null || echo 0) + 1 ))
echo $n > ')" +
             count.string() + R"('
echo '{"event":"hello","version":"0"}'
if [ $n = 1 ]; then
  read line
  echo '{"event":"ready","roots":["/x/Data"]}'
  sleep 0.2
  exit 1
fi
while read line; do
  echo '{"event":"spawned","pid":4242}'
done
)");

  const auto vfs = createVfsConnector();
  VfsSpawnRequest r;
  r.argv             = {"true"};
  r.workingDirectory = "/";

  vfs->activate();
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(2)));

  try {
    vfs->spawn(r);
    FAIL() << "spawn() started the program without the virtual file system";
  } catch (const std::runtime_error& e) {
    const std::string what = e.what();
    EXPECT_NE(what.find("lost before the program started"), std::string::npos) << what;
    EXPECT_NE(what.find("mo2-vfs ended"), std::string::npos) << what;
  }
  EXPECT_EQ(readFile(count), "1\n");

  // the next Run, unhooked, starts a new helper
  EXPECT_EQ(vfs->spawn(r), 4242);
}

// the helper ended as it replied to the mount, and both were handled by the same pass
// of the event loop: activate() fails instead of leaving an active file system without
// a helper
TEST_F(VfsConnectorTest, HelperEndingAsItMountsIsException)
{
  const auto marker = m_state.path() / "mount-read";
  fakeHelper(R"([ "$1" = "--cleanup" ] && exit 0
if [ "$1" = "--list-mounts" ]; then echo '{"roots":[]}'; exit 0; fi
echo '{"event":"hello","version":"0"}'
read line
touch ')" + marker.string() +
             R"('
sleep 0.3
echo '{"event":"ready","roots":["/x/Data"]}'
exit 1
)");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  // blocks the event loop of the mount request until the helper has replied and ended
  QTimer poll;
  poll.setInterval(5);
  QObject::connect(&poll, &QTimer::timeout, [&] {
    if (fs::exists(marker)) {
      poll.stop();
      ::usleep(800 * 1000);
    }
  });
  poll.start();

  EXPECT_THROW(vfs->activate(), std::runtime_error);
  EXPECT_FALSE(vfs->isActive());
  processEvents(100);
  EXPECT_EQ(called, 1);
}

// the helper runs in a session of its own: the signals of the terminal of Mod
// Organizer don't reach it
TEST_F(VfsConnectorTest, HelperHasItsOwnSession)
{
  const auto statFile = m_state.path() / "fake.stat";
  fakeHelper("[ \"$1\" = \"--cleanup\" ] && exit 0\n"
             "cat /proc/$$/stat > '" +
             statFile.string() +
             "'\n"
             "echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"error\",\"code\":\"io\",\"message\":\"no\"}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  EXPECT_THROW(vfs->activate(), std::runtime_error);

  const auto st = procStat(statFile);
  EXPECT_NE(st.session, 0);
  EXPECT_NE(st.session, ::getsid(0));
  EXPECT_NE(st.pgrp, ::getpgrp());
}

// refreshes started from the event loop of the mount request see an active file
// system (and are deferred)
TEST_F(VfsConnectorTest, ActiveWhileActivating)
{
  fakeHelper("[ \"$1\" = \"--cleanup\" ] && exit 0\n"
             "echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "sleep 0.5\n"
             "echo '{\"event\":\"ready\",\"roots\":[]}'\n"
             "read line\n"
             "echo '{\"event\":\"unmounted\"}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  bool ran = false, activeInside = false;
  QTimer::singleShot(100, [&] {
    ran          = true;
    activeInside = vfs->isActive();
  });

  EXPECT_FALSE(vfs->isActive());
  vfs->activate();
  EXPECT_TRUE(ran);
  EXPECT_TRUE(activeInside);
  EXPECT_TRUE(vfs->isActive());

  vfs->releaseIfIdle();
  EXPECT_FALSE(vfs->isActive());
  processEvents(100);
  EXPECT_EQ(called, 1);
}

// a failed activation delivers the deactivation callback (the refresh deferred while
// activating runs)
TEST_F(VfsConnectorTest, FailedActivationCallsBack)
{
  fakeHelper("[ \"$1\" = \"--cleanup\" ] && exit 0\n"
             "echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"error\",\"code\":\"io\",\"message\":\"no\"}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  EXPECT_THROW(vfs->activate(), std::runtime_error);
  EXPECT_FALSE(vfs->isActive());
  processEvents(100);
  EXPECT_EQ(called, 1);
}

// the helper could not unmount when the watched programs ended: the file system stays
// active (no refresh over the mount) until the helper reports the unmount it retries
TEST_F(VfsConnectorTest, FailedAutoUnmountKeepsActive)
{
  fakeHelper("[ \"$1\" = \"--cleanup\" ] && exit 0\n"
             "echo '{\"event\":\"hello\",\"version\":\"0\"}'\n"
             "read line\n"
             "echo '{\"event\":\"ready\",\"roots\":[\"/x/Data\"]}'\n"
             "read line\n"
             "echo '{\"event\":\"ok\"}'\n"
             "echo '{\"event\":\"error\",\"code\":\"io\",\"message\":"
             "\"automatic unmount failed: boom\",\"path\":\"/x/Data\","
             "\"spontaneous\":true}'\n"
             "sleep 1\n"
             "echo '{\"event\":\"unmounted\"}'\n"
             "read line\n");

  const auto vfs = createVfsConnector();
  int called     = 0;
  vfs->setDeactivatedCallback([&] {
    ++called;
  });

  vfs->activate();
  vfs->watchProcessGroup(12345);
  ASSERT_TRUE(vfs->isActive());

  // the error is not the end of the file system
  processEvents(300);
  EXPECT_TRUE(vfs->isActive());
  EXPECT_EQ(called, 0);
  EXPECT_TRUE(vfs->staleMounts().contains("/x/Data"));
  EXPECT_FALSE(vfs->waitInactive(std::chrono::milliseconds(200)));

  // the retry worked
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(3)));
  processEvents(100);
  EXPECT_EQ(called, 1);
  EXPECT_TRUE(vfs->takeLostReason().contains("boom"));
}

TEST_F(VfsConnectorTest, StaleMountsReported)
{
  fakeHelper("if [ \"$1\" = \"--cleanup\" ]; then\n"
             "  echo '{\"root\":\"/x\",\"ok\":false}'\n"
             "  exit 1\n"
             "fi\n");

  const auto vfs = createVfsConnector();
  EXPECT_EQ(vfs->staleMounts(), QStringList{"/x"});
}

TEST_F(VfsConnectorTest, NoStaleMountsWhenCleanupSucceeds)
{
  fakeHelper("echo '{\"root\":\"/x\",\"ok\":true}'\nexit 0\n");

  const auto vfs = createVfsConnector();
  EXPECT_TRUE(vfs->staleMounts().isEmpty());
}

TEST_F(VfsConnectorTest, HostBridgeRunsTheHelperThroughDistroboxHostExec)
{
  if (!requireVfs())
    GTEST_SKIP();

  const auto bin      = m_state.path() / "bin";
  const auto hostExec = bin / "distrobox-host-exec";
  const auto marker   = m_state.path() / "bridge-used";
  fs::create_directories(bin);
  {
    std::ofstream(hostExec) << "#!/bin/sh\ntouch '" << marker.string()
                            << "'\nexec \"$@\"\n";
  }
  fs::permissions(hostExec, fs::perms::owner_all);
  const auto oldPath = qgetenv("PATH");
  qputenv("PATH", QFile::encodeName(q(bin)) + ":" + oldPath);
  qputenv("MO2_VFS_BRIDGE", "host");

  Layout l;
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  {
    const auto vfs = createVfsConnector();
    Release release{*vfs};
    vfs->updateMapping(l.mapping());
    vfs->activate();
    EXPECT_TRUE(fs::exists(l.data / "a.esp"));
  }
  qputenv("PATH", oldPath);
  EXPECT_TRUE(fs::exists(marker));
}

namespace
{
// Mod Organizer in a container: the helper is not the process it starts, which is only
// a client whose end the helper sees as the end of its standard input
struct HostBridge
{
  QByteArray oldPath = qgetenv("PATH");

  explicit HostBridge(const fs::path& bin)
  {
    const auto hostExec = bin / "distrobox-host-exec";
    fs::create_directories(bin);
    std::ofstream(hostExec) << "#!/bin/sh\n\"$@\"\n";
    fs::permissions(hostExec, fs::perms::owner_all);
    qputenv("PATH", QFile::encodeName(q(bin)) + ":" + oldPath);
    qputenv("MO2_VFS_BRIDGE", "host");
  }

  ~HostBridge() { qputenv("PATH", oldPath); }
};

bool isRunningHelper(pid_t pid)
{
  const auto stat = fs::path("/proc") / std::to_string(pid) / "stat";
  const auto st   = procStat(stat);
  return st.state != '?' && st.state != 'Z' &&
         readFile(stat).find("(mo2-vfs)") != std::string::npos;
}

// the helper that wrote its state file in `dir`, stopped; it goes on (and ends, as its
// client is gone) if the test failed to end it
struct StoppedHelper
{
  pid_t pid = 0;

  explicit StoppedHelper(const fs::path& dir)
  {
    for (const auto& e : fs::directory_iterator(dir)) {
      const auto name = e.path().filename().string();
      if (name.starts_with("state-")) {
        pid = std::stoi(name.substr(6));
      }
    }
    if (pid > 0 && isRunningHelper(pid)) {
      ::kill(pid, SIGSTOP);
    } else {
      pid = 0;
    }
  }

  ~StoppedHelper()
  {
    if (pid > 0 && isRunningHelper(pid)) {
      ::kill(pid, SIGCONT);
    }
  }
};
}  // namespace

// a stopped helper on the host that no program needs: ending its client is not enough,
// its mount would stay
TEST_F(VfsConnectorTest, HungHelperOnTheHostIsKilled)
{
  if (!requireVfs())
    GTEST_SKIP();

  const HostBridge bridge(m_state.path() / "bin");
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  qputenv("MO2_VFS_TIMEOUT_MS", "500");

  Layout l;
  const auto vfs = createVfsConnector();
  vfs->updateMapping(l.mapping());
  vfs->activate();

  const StoppedHelper helper(m_state.path());
  ASSERT_GT(helper.pid, 0);
  ASSERT_NE(helperPid(), helper.pid);  // not a child of this process

  vfs->updateMapping(l.mapping());  // times out
  EXPECT_FALSE(isRunningHelper(helper.pid));
  EXPECT_FALSE(vfs->isActive());
  EXPECT_FALSE(mounted(l.data));
}

// with a program that uses its mount, it is only killed once the mount is gone
TEST_F(VfsConnectorTest, HungHelperOnTheHostIsKilledOnceItsMountIsGone)
{
  if (!requireVfs())
    GTEST_SKIP();

  const HostBridge bridge(m_state.path() / "bin");
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  qputenv("MO2_VFS_TIMEOUT_MS", "500");
  qputenv("MO2_VFS_RECHECK_MS", "100");

  Layout l;
  const auto vfs = createVfsConnector();
  vfs->updateMapping(l.mapping());
  vfs->activate();

  VfsSpawnRequest r;
  r.argv             = {"sleep", "60"};
  r.workingDirectory = "/";
  const auto program = static_cast<pid_t>(vfs->spawn(r));
  ASSERT_GT(program, 0);

  const StoppedHelper helper(m_state.path());
  ASSERT_GT(helper.pid, 0);

  vfs->updateMapping(l.mapping());  // times out
  processEvents(500);
  EXPECT_TRUE(isRunningHelper(helper.pid));
  EXPECT_TRUE(vfs->isActive());

  // as the user is told to do
  EXPECT_EQ(QProcess::execute("fusermount3", {"-uz", q(l.data)}), 0);
  EXPECT_TRUE(vfs->waitInactive(std::chrono::seconds(10)));
  EXPECT_FALSE(isRunningHelper(helper.pid));

  // only the helper: its programs go on
  EXPECT_EQ(::kill(program, 0), 0);
  ::kill(program, SIGKILL);
}

TEST_F(VfsConnectorTest, ParamsSkipListsAreSent)
{
  if (!requireVfs())
    GTEST_SKIP();

  Layout l;
  l.tmp.createFile("mods/A/a.esp.mohidden");
  l.tmp.createFile("mods/A/fomod/info.xml");
  qputenv("MO2_VFS_BINARY", vfsBinary().toUtf8());
  const auto vfs = createVfsConnector();
  Release release{*vfs};

  vfs->updateParams(MOBase::log::Debug, env::CoreDumpTypes::Mini, "/tmp/dumps",
                    std::chrono::seconds(0), "", {".mohidden"}, {"fomod"});
  vfs->updateMapping(l.mapping());
  vfs->activate();

  EXPECT_TRUE(fs::exists(l.data / "a.esp"));
  EXPECT_FALSE(fs::exists(l.data / "a.esp.mohidden"));
  EXPECT_FALSE(fs::exists(l.data / "fomod"));
}

TEST_F(VfsConnectorTest, AcceptsForcedLibraries)
{
  fakeHelper("exit 0\n");
  const auto vfs = createVfsConnector();

  // nothing to configure, but OrganizerCore calls it
  vfs->updateForcedLibraries({});
  EXPECT_EQ(vfs->name(), "mo2-vfs");
}

// shown in the about dialog and logged on startup
TEST(VfsConnector, NoUsvfsOnLinux)
{
  EXPECT_EQ(MOShared::getUsvfsVersionString(), "none");
}

// the variables of the tests can only shorten the timeouts; an empty, zero, negative or
// invalid value is the default
TEST(VfsTimeouts, VariablesOnlyShortenThem)
{
  using namespace std::chrono_literals;

  const auto oldTimeout = qgetenv("MO2_VFS_TIMEOUT_MS");
  const auto oldRecheck = qgetenv("MO2_VFS_RECHECK_MS");

  qunsetenv("MO2_VFS_TIMEOUT_MS");
  qunsetenv("MO2_VFS_RECHECK_MS");
  EXPECT_EQ(vfsMountTimeout(), 30s);
  EXPECT_EQ(vfsRecheckInterval(), 5s);

  qputenv("MO2_VFS_TIMEOUT_MS", "200");
  qputenv("MO2_VFS_RECHECK_MS", "100");
  EXPECT_EQ(vfsMountTimeout(), 200ms);
  EXPECT_EQ(vfsRecheckInterval(), 100ms);

  qputenv("MO2_VFS_TIMEOUT_MS", "999999");
  qputenv("MO2_VFS_RECHECK_MS", "999999");
  EXPECT_EQ(vfsMountTimeout(), 30s);
  EXPECT_EQ(vfsRecheckInterval(), 5s);

  for (const char* bad : {"0", "-5", "abc"}) {
    qputenv("MO2_VFS_TIMEOUT_MS", bad);
    qputenv("MO2_VFS_RECHECK_MS", bad);
    EXPECT_EQ(vfsMountTimeout(), 30s) << bad;
    EXPECT_EQ(vfsRecheckInterval(), 5s) << bad;
  }

  for (const auto& [name, old] : {std::pair{"MO2_VFS_TIMEOUT_MS", oldTimeout},
                                  std::pair{"MO2_VFS_RECHECK_MS", oldRecheck}}) {
    if (old.isNull()) {
      qunsetenv(name);
    } else {
      qputenv(name, old);
    }
  }
}
