#include "../src/linux/privatetemp_linux.h"
#include "tempdir.h"

#include <QDir>
#include <QFile>
#include <QProcessEnvironment>
#include <QString>

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <fstream>
#include <string>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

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

TEST(PrivateTemp, RestoreOriginal)
{
  QProcessEnvironment env;
  env.insert("TMPDIR", "/tmp/mo2-abcdef");
  env.insert("OTHER", "1");

  privatetemp::setOriginalForTesting(QStringLiteral("/var/tmp/user"));
  privatetemp::restoreOriginal(env);
  EXPECT_EQ(env.value("TMPDIR"), "/var/tmp/user");
  EXPECT_EQ(env.value("OTHER"), "1");

  env.insert("TMPDIR", "/tmp/mo2-abcdef");
  privatetemp::setOriginalForTesting(std::nullopt);
  privatetemp::restoreOriginal(env);
  EXPECT_FALSE(env.contains("TMPDIR"));

  // nothing installed: the environment is left as it is
  env.insert("TMPDIR", "/somewhere");
  privatetemp::resetForTesting();
  privatetemp::restoreOriginal(env);
  EXPECT_EQ(env.value("TMPDIR"), "/somewhere");
}

// install() in a child process: TMPDIR and QDir::tempPath() point to the new directory,
// a second call changes nothing, and a normal exit removes the directory
TEST(PrivateTemp, InstallInAChild)
{
  TempDir base;
  const auto result = base.path() / "result.txt";

  const pid_t pid = ::fork();
  if (pid == 0) {
    ::setenv("TMPDIR", base.path().c_str(), 1);
    privatetemp::install();
    const auto first = QDir::tempPath();
    privatetemp::install();

    QProcessEnvironment env;
    env.insert("TMPDIR", first);
    privatetemp::restoreOriginal(env);

    std::ofstream(result) << first.toStdString() << "\n"
                          << QDir::tempPath().toStdString() << "\n"
                          << env.value("TMPDIR").toStdString() << "\n"
                          << (fs::is_directory(first.toStdString()) ? "dir" : "none")
                          << "\n";
    std::exit(0);
  }

  int status = 0;
  ASSERT_EQ(::waitpid(pid, &status, 0), pid);
  ASSERT_TRUE(WIFEXITED(status));
  ASSERT_EQ(WEXITSTATUS(status), 0);

  std::ifstream in(result);
  std::string first, second, restored, kind;
  std::getline(in, first);
  std::getline(in, second);
  std::getline(in, restored);
  std::getline(in, kind);

  EXPECT_EQ(first.rfind((base.path() / "mo2-").string(), 0), 0u) << first;
  EXPECT_EQ(second, first);
  EXPECT_EQ(restored, base.path().string());
  EXPECT_EQ(kind, "dir");
  EXPECT_FALSE(fs::exists(first)) << "removed at exit";
}

// a child forked after install() that exits with exit() (atexit handlers run in it too)
// must not remove the directory of the process that owns it
TEST(PrivateTemp, ForkedChildDoesNotRemoveTheDirectory)
{
  TempDir base;
  const auto result = base.path() / "result.txt";

  const pid_t pid = ::fork();
  if (pid == 0) {
    ::setenv("TMPDIR", base.path().c_str(), 1);
    privatetemp::install();
    const auto dir = QDir::tempPath().toStdString();

    const pid_t grandchild = ::fork();
    if (grandchild == 0) {
      std::exit(0);
    }
    int status = 0;
    ::waitpid(grandchild, &status, 0);

    std::ofstream(result) << (fs::is_directory(dir) ? "kept" : "removed") << "\n";
    std::exit(0);
  }

  int status = 0;
  ASSERT_EQ(::waitpid(pid, &status, 0), pid);
  ASSERT_TRUE(WIFEXITED(status));
  EXPECT_EQ(slurp(result), "kept");
}
