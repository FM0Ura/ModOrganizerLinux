#include "../src/linux/privatetemp_linux.h"
#include "tempdir.h"

#include <QDir>
#include <QFile>
#include <QString>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace fs = std::filesystem;

namespace
{
QString q(const fs::path& p)
{
  return QString::fromStdString(p.string());
}

std::string slurp(const fs::path& p)
{
  std::ifstream in(p);
  std::string s;
  std::getline(in, s);
  return s;
}

// the pid of a child that already exited (and was reaped): no process has it
pid_t deadPid()
{
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::_exit(0);
  }
  int status = 0;
  ::waitpid(pid, &status, 0);
  return pid;
}

// runs `scenario` of privatetempChild() in a new process of this test binary, with
// TMPDIR set to `base`, and returns its wait status. A new program and not a plain
// fork(): the child calls Qt and the logger, which the child of a fork() of a
// multithreaded process must not
int runChild(const char* scenario, const fs::path& base, const fs::path& result)
{
  std::vector<std::string> env;
  for (char** e = environ; *e; ++e) {
    const std::string_view v(*e);
    if (!v.starts_with("TMPDIR=") && !v.starts_with("MO2_PRIVATETEMP_")) {
      env.emplace_back(v);
    }
  }
  env.push_back("TMPDIR=" + base.string());
  env.push_back(std::string("MO2_PRIVATETEMP_CHILD=") + scenario);
  env.push_back("MO2_PRIVATETEMP_RESULT=" + result.string());

  std::vector<char*> envp;
  for (auto& v : env) {
    envp.push_back(v.data());
  }
  envp.push_back(nullptr);

  const std::string self = fs::read_symlink("/proc/self/exe").string();
  std::string arg0       = self;
  char* argv[]           = {arg0.data(), nullptr};

  // only execve() and _exit() between fork() and the new program, both
  // async-signal-safe (<spawn.h> is shadowed by src/spawn.h in the include path)
  const pid_t pid = ::fork();
  if (pid == 0) {
    ::execve(self.c_str(), argv, envp.data());
    ::_exit(127);
  }
  if (pid < 0) {
    return -1;
  }

  int status = 0;
  if (::waitpid(pid, &status, 0) != pid) {
    return -1;
  }
  return status;
}

void makeDir(const fs::path& p, const std::string* owner)
{
  fs::create_directories(p);
  if (owner) {
    std::ofstream(p / "owner.pid") << *owner << "\n";
  }
}
}  // namespace

TEST(PrivateTemp, SetUpCreatesPrivateDir)
{
  TempDir base;
  const auto dir = privatetemp::setUp(q(base.path()), 4242);
  ASSERT_FALSE(dir.isEmpty());
  EXPECT_TRUE(dir.startsWith(q(base.path() / "mo2-"))) << dir.toStdString();

  struct stat st{};
  ASSERT_EQ(::lstat(dir.toLocal8Bit().constData(), &st), 0);
  EXPECT_TRUE(S_ISDIR(st.st_mode));
  EXPECT_EQ(st.st_mode & 07777, 0700u);
  EXPECT_EQ(st.st_uid, ::getuid());

  EXPECT_EQ(slurp(fs::path(dir.toStdString()) / "owner.pid"), "4242");
}

TEST(PrivateTemp, SetUpFailsInAMissingBase)
{
  TempDir base;
  EXPECT_TRUE(privatetemp::setUp(q(base.path() / "missing"), 1).isEmpty());
}

TEST(PrivateTemp, CleanStaleRemovesOnlyDeadOwners)
{
  TempDir base;
  const auto dead  = std::to_string(deadPid());
  const auto alive = std::to_string(::getpid());

  makeDir(base.path() / "mo2-dead01", &dead);
  makeDir(base.path() / "mo2-alive1", &alive);
  makeDir(base.path() / "mo2-nopid1", nullptr);
  makeDir(base.path() / "outro-1", &dead);
  std::ofstream(base.path() / "mo2-dead01" / "file.txt") << "x";

  // a symbolic link named like ours, to a directory with a dead owner, is not followed
  TempDir other;
  makeDir(other.path() / "target", &dead);
  fs::create_directory_symlink(other.path() / "target", base.path() / "mo2-link01");

  privatetemp::cleanStale(q(base.path()));

  EXPECT_FALSE(fs::exists(base.path() / "mo2-dead01"));
  EXPECT_TRUE(fs::exists(base.path() / "mo2-alive1"));
  EXPECT_TRUE(fs::exists(base.path() / "mo2-nopid1"));
  EXPECT_TRUE(fs::exists(base.path() / "outro-1"));
  EXPECT_TRUE(fs::exists(other.path() / "target" / "owner.pid"));
}

// the child side of runChild(), called by main() (test_main.cpp) when
// MO2_PRIVATETEMP_CHILD is set; the return value is the exit code, given to exit() so
// that the atexit handlers run as at a normal exit
int privatetempChild(const char* scenario)
{
  const fs::path result = qEnvironmentVariable("MO2_PRIVATETEMP_RESULT").toStdString();
  const std::string_view name(scenario);
  std::ofstream out(result);

  if (name == "install") {
    privatetemp::install();
    const auto first = privatetemp::path();
    privatetemp::install();

    out << first.toStdString() << "\n"
        << privatetemp::path().toStdString() << "\n"
        << qgetenv("TMPDIR").toStdString() << "\n"
        << QDir::tempPath().toStdString() << "\n"
        << (fs::is_directory(first.toStdString()) ? "dir" : "none") << "\n";
    return 0;
  }

  if (name == "path") {
    out << privatetemp::path().toStdString() << "\n";
    return 0;
  }

  if (name == "forked") {
    privatetemp::install();
    const auto dir = privatetemp::path().toStdString();

    // this process has a single thread: fork() is safe here
    const pid_t grandchild = ::fork();
    if (grandchild == 0) {
      std::exit(0);
    }
    int status = 0;
    ::waitpid(grandchild, &status, 0);

    out << (fs::is_directory(dir) ? "kept" : "removed") << "\n";
    return 0;
  }

  if (name == "remove") {
    privatetemp::install();
    const auto dir = privatetemp::path().toStdString();
    privatetemp::remove();

    out << dir << "\n"
        << (fs::exists(dir) ? "kept" : "removed") << "\n"
        << privatetemp::path().toStdString() << "\n";
    return 0;
  }

  return 2;
}

// install() in a child process: path() is a new mo2-* directory of the original
// TMPDIR, TMPDIR and QDir::tempPath() are left as they were, a second call changes
// nothing, and a normal exit removes the directory
TEST(PrivateTemp, InstallInAChild)
{
  TempDir base;
  const auto result = base.path() / "result.txt";

  const int status = runChild("install", base.path(), result);
  ASSERT_TRUE(WIFEXITED(status)) << status;
  ASSERT_EQ(WEXITSTATUS(status), 0);

  std::ifstream in(result);
  std::string first, second, env, temp, kind;
  std::getline(in, first);
  std::getline(in, second);
  std::getline(in, env);
  std::getline(in, temp);
  std::getline(in, kind);

  EXPECT_EQ(first.rfind((base.path() / "mo2-").string(), 0), 0u) << first;
  EXPECT_EQ(second, first);
  EXPECT_EQ(env, base.path().string()) << "TMPDIR of the process changed";
  EXPECT_EQ(temp, base.path().string()) << "QDir::tempPath() changed";
  EXPECT_EQ(kind, "dir");
  EXPECT_FALSE(fs::exists(first)) << "removed at exit";
}

// without install() (or when it failed), path() is the shared temporary directory
TEST(PrivateTemp, PathWithoutInstallIsTheTemporaryDirectory)
{
  TempDir base;
  const auto result = base.path() / "result.txt";

  const int status = runChild("path", base.path(), result);
  ASSERT_TRUE(WIFEXITED(status)) << status;
  EXPECT_EQ(slurp(result), base.path().string());
}

// a child forked after install() that exits with exit() (atexit handlers run in it too)
// must not remove the directory of the process that owns it
TEST(PrivateTemp, ForkedChildDoesNotRemoveTheDirectory)
{
  TempDir base;
  const auto result = base.path() / "result.txt";

  const int status = runChild("forked", base.path(), result);
  ASSERT_TRUE(WIFEXITED(status)) << status;
  EXPECT_EQ(slurp(result), "kept");
}

// remove() (before the execv() of a self-update, which skips the atexit handlers)
// removes the directory, and path() falls back to the shared temporary directory
TEST(PrivateTemp, RemoveBeforeExec)
{
  TempDir base;
  const auto result = base.path() / "result.txt";

  const int status = runChild("remove", base.path(), result);
  ASSERT_TRUE(WIFEXITED(status)) << status;
  ASSERT_EQ(WEXITSTATUS(status), 0);

  std::ifstream in(result);
  std::string dir, state, after;
  std::getline(in, dir);
  std::getline(in, state);
  std::getline(in, after);

  EXPECT_EQ(dir.rfind((base.path() / "mo2-").string(), 0), 0u) << dir;
  EXPECT_EQ(state, "removed");
  EXPECT_FALSE(fs::exists(dir));
  EXPECT_EQ(after, base.path().string());
}
