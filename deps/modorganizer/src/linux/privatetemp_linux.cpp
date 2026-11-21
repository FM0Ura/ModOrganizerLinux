// A private temporary directory for the whole process (privatetemp_linux.h).

#include "privatetemp_linux.h"

#include <uibase/log.h>

#include <QByteArray>
#include <QDir>
#include <QFile>

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace privatetemp
{
namespace
{
  // set once install() changed TMPDIR: the original value, nullopt when it was unset
  bool g_installed = false;
  std::optional<QString> g_original;
  // the private directory, removed at exit by the process that created it
  std::string g_dir;
  pid_t g_owner = 0;

  constexpr char Prefix[]    = "mo2-";
  constexpr char OwnerFile[] = "owner.pid";

  void removeAtExit()
  {
    // a child forked after install() runs the atexit handlers too when it calls exit()
    if (g_dir.empty() || ::getpid() != g_owner) {
      return;
    }
    std::error_code ec;
    std::filesystem::remove_all(g_dir, ec);
  }

  // the pid of owner.pid in the directory `dirFd`, or 0
  long readOwner(int dirFd)
  {
    const int fd = ::openat(dirFd, OwnerFile, O_RDONLY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0) {
      return 0;
    }

    char buf[32] = {};
    const auto n = ::read(fd, buf, sizeof(buf) - 1);
    ::close(fd);
    if (n <= 0) {
      return 0;
    }

    char* end    = nullptr;
    const long p = std::strtol(buf, &end, 10);
    if (end == buf || (*end != '\0' && *end != '\n') || p <= 0) {
      return 0;
    }
    return p;
  }

  bool processExists(long pid)
  {
    return std::filesystem::exists("/proc/" + std::to_string(pid));
  }
}  // namespace

QString setUp(const QString& base, qint64 pid)
{
  std::string tpl = QFile::encodeName(base).toStdString() + "/" + Prefix + "XXXXXX";

  if (!::mkdtemp(tpl.data())) {
    MOBase::log::warn("cannot create a private temporary directory in {}: {}", base,
                      std::strerror(errno));
    return {};
  }

  // mkdtemp() creates it with 0700 already, whatever the umask
  const auto owner = tpl + "/" + OwnerFile;
  const int fd =
      ::open(owner.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
  const auto content = std::to_string(pid) + "\n";

  if (fd < 0 || ::write(fd, content.data(), content.size()) !=
                    static_cast<ssize_t>(content.size())) {
    MOBase::log::warn("cannot write {}: {}", owner, std::strerror(errno));
    if (fd >= 0) {
      ::close(fd);
    }
    std::error_code ec;
    std::filesystem::remove_all(tpl, ec);
    return {};
  }
  ::close(fd);

  return QFile::decodeName(tpl.c_str());
}

void cleanStale(const QString& base)
{
  const auto baseName = QFile::encodeName(base).toStdString();
  const int baseFd    = ::open(baseName.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  if (baseFd < 0) {
    return;
  }

  DIR* d = ::fdopendir(::dup(baseFd));
  if (!d) {
    ::close(baseFd);
    return;
  }

  const uid_t uid = ::getuid();

  while (const dirent* e = ::readdir(d)) {
    const std::string name = e->d_name;
    if (name.rfind(Prefix, 0) != 0) {
      continue;
    }

    // a real directory of this user, never a symbolic link
    struct stat st{};
    if (::fstatat(baseFd, name.c_str(), &st, AT_SYMLINK_NOFOLLOW) != 0 ||
        !S_ISDIR(st.st_mode) || st.st_uid != uid) {
      continue;
    }

    const int dirFd =
        ::openat(baseFd, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (dirFd < 0) {
      continue;
    }
    const long owner = readOwner(dirFd);
    ::close(dirFd);

    if (owner == 0 || processExists(owner)) {
      continue;
    }

    const auto path = baseName + "/" + name;
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    if (ec) {
      MOBase::log::warn("cannot remove the stale temporary directory {}: {}", path,
                        ec.message());
    } else {
      MOBase::log::debug("removed the stale temporary directory {} (pid {})", path,
                         owner);
    }
  }

  ::closedir(d);
  ::close(baseFd);
}

void install()
{
  static bool done = false;
  if (done) {
    return;
  }
  done = true;

  std::optional<QString> original;
  if (qEnvironmentVariableIsSet("TMPDIR")) {
    original = qEnvironmentVariable("TMPDIR");
  }

  const QString base =
      (original && !original->isEmpty()) ? *original : QStringLiteral("/tmp");

  cleanStale(base);

  const auto dir = setUp(base, ::getpid());
  if (dir.isEmpty()) {
    // the shared directory, as before
    return;
  }

  g_dir       = QFile::encodeName(dir).toStdString();
  g_owner     = ::getpid();
  g_original  = original;
  g_installed = true;
  qputenv("TMPDIR", QFile::encodeName(dir));
  std::atexit(removeAtExit);

  MOBase::log::debug("private temporary directory: {}", dir);
}

void restoreOriginal(QProcessEnvironment& env)
{
  if (!g_installed) {
    return;
  }

  if (g_original) {
    env.insert(QStringLiteral("TMPDIR"), *g_original);
  } else {
    env.remove(QStringLiteral("TMPDIR"));
  }
}

void setOriginalForTesting(std::optional<QString> original)
{
  g_installed = true;
  g_original  = std::move(original);
}

void resetForTesting()
{
  g_installed = false;
  g_original.reset();
}
}  // namespace privatetemp
