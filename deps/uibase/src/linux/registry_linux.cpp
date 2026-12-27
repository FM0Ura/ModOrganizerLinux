// Linux implementation of WriteRegistryValue(): WritePrivateProfileStringW semantics
// on a plain INI file.
//
// - section and key names are matched case-insensitively, after trimming whitespace,
//   and keep their existing spelling; the first section of a name is the one that is
//   changed or removed, the same one the reader uses (uibase/linux/inifile.h),
// - a missing key is added after the last non-blank line of its section, a missing
//   section is added at the end of the file, a missing file is created,
// - a null key removes the whole section, a null value removes the key,
// - every other byte of the file is preserved; new lines use the file's line ending
//   (CRLF for new files and files without line breaks, these are Windows INI files),
// - the file keeps its encoding (see iniencoding_linux.h); the first text that isn't
//   ASCII makes a file Windows-1252, as the ANSI functions of the games read it, or
//   UTF-8 when Windows-1252 doesn't have it or the reader would take it for UTF-8,
// - text that the encoding of the file doesn't have is refused (EILSEQ) without
//   changing the file, and so are UTF-16BE files,
// - a file without write permission for its owner is the equivalent of the read-only
//   attribute: with a GUI, the same dialog as on Windows offers to clear it,
// - an existing file is replaced with a rename, so that a write that fails halfway
// (disk
//   full, a crash) leaves the old one; it is written in place when it can't be replaced
//   (see replaceFile()),
// - failures return false with errno set.

#include "iniencoding_linux.h"
#include "log.h"
#include "registry.h"
#include "report.h"

#include <QApplication>
#include <QByteArray>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QString>

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <optional>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace MOBase
{

namespace
{

  struct Line
  {
    QString text;        // without the line ending
    QString terminator;  // "\r\n", "\n" or "" (last line without line ending)
  };

  struct IniFile
  {
    QByteArray bom;
    linux::IniEncoding encoding;
    bool ascii;  // no BOM and only ASCII, new files included: any encoding fits
    std::vector<Line> lines;
    QString eol;
  };

  // reads the whole file; a missing file is empty
  std::optional<QByteArray> readFile(const QByteArray& path)
  {
    const int fd = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
      if (errno == ENOENT) {
        return QByteArray();
      }
      return std::nullopt;
    }

    QByteArray data;
    char buffer[65536];

    for (;;) {
      const ssize_t n = ::read(fd, buffer, sizeof(buffer));
      if (n < 0) {
        if (errno == EINTR) {
          continue;
        }
        const int e = errno;
        ::close(fd);
        errno = e;
        return std::nullopt;
      }

      if (n == 0) {
        break;
      }

      data.append(buffer, n);
    }

    ::close(fd);
    return data;
  }

  // writes everything and closes the file, also on failure
  bool writeAndClose(int fd, const QByteArray& data)
  {
    const char* p   = data.constData();
    std::size_t len = static_cast<std::size_t>(data.size());

    while (len > 0) {
      const ssize_t n = ::write(fd, p, len);
      if (n < 0) {
        if (errno == EINTR) {
          continue;
        }
        const int e = errno;
        ::close(fd);
        errno = e;
        return false;
      }

      p += n;
      len -= static_cast<std::size_t>(n);
    }

    return ::close(fd) == 0;
  }

  // writes the data to a temporary file next to an existing file and renames it over
  // the file; empty if the file has to be written in place instead: it doesn't exist
  // yet, it has other hard links or another owner (a new file would lose them), the
  // directory isn't writable, or it can't be renamed over (a file mapping of the
  // virtual file system)
  std::optional<bool> replaceFile(const QByteArray& path, const QByteArray& data)
  {
    // the file behind the symbolic links, which are kept
    char* resolved = ::realpath(path.constData(), nullptr);
    if (!resolved) {
      return {};
    }
    const QByteArray target(resolved);
    std::free(resolved);

    struct stat st;
    if (::stat(target.constData(), &st) != 0 || !S_ISREG(st.st_mode) ||
        st.st_nlink != 1 || st.st_uid != ::geteuid()) {
      return {};
    }

    // a rename only needs the permissions of the directory
    if (::access(target.constData(), W_OK) != 0) {
      return false;
    }

    QByteArray temp = target + ".XXXXXX";
    const int fd    = ::mkostemp(temp.data(), O_CLOEXEC);
    if (fd < 0) {
      return {};
    }

    struct stat tempStat;
    if (::fstat(fd, &tempStat) != 0 ||
        (tempStat.st_gid != st.st_gid &&
         ::fchown(fd, static_cast<uid_t>(-1), st.st_gid) != 0) ||
        ::fchmod(fd, st.st_mode & 07777) != 0) {
      ::close(fd);
      ::unlink(temp.constData());
      return {};
    }

    if (!writeAndClose(fd, data)) {
      // writing in place would fail too, after emptying the file
      const int e = errno;
      ::unlink(temp.constData());
      errno = e;
      return false;
    }

    if (::rename(temp.constData(), target.constData()) != 0) {
      ::unlink(temp.constData());
      return {};
    }

    return true;
  }

  bool writeFile(const QByteArray& path, const QByteArray& data)
  {
    if (const auto r = replaceFile(path, data)) {
      return *r;
    }

    const int fd =
        ::open(path.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0) {
      return false;
    }

    return writeAndClose(fd, data);
  }

  std::optional<IniFile> parse(const QByteArray& data)
  {
    const linux::IniText decoded = linux::decodeIni(data);

    // UTF-16BE, or a file that wouldn't get its own bytes back
    if (data.startsWith("\xfe\xff") || linux::encodeIni(decoded) != data) {
      errno = EILSEQ;
      return std::nullopt;
    }

    const QString& text = decoded.text;

    IniFile ini;
    ini.bom      = decoded.bom;
    ini.encoding = decoded.encoding;
    ini.ascii    = std::all_of(data.begin(), data.end(), [](char c) {
      return static_cast<unsigned char>(c) < 0x80;
    });
    ini.eol      = (text.contains("\r\n") || !text.contains('\n')) ? "\r\n" : "\n";

    qsizetype start = 0;
    while (start < text.size()) {
      const qsizetype nl = text.indexOf('\n', start);
      if (nl < 0) {
        ini.lines.push_back({text.mid(start), {}});
        break;
      }

      const bool cr = nl > start && text[nl - 1] == '\r';
      ini.lines.push_back(
          {text.mid(start, nl - start - (cr ? 1 : 0)), cr ? "\r\n" : "\n"});
      start = nl + 1;
    }

    return ini;
  }

  // empty if the encoding of the file doesn't have one of the characters
  std::optional<QByteArray> serialize(const IniFile& ini)
  {
    linux::IniText out{ini.bom, ini.encoding, {}};
    for (const auto& line : ini.lines) {
      out.text += line.text + line.terminator;
    }

    if (ini.ascii) {
      const auto ansi =
          linux::encodeIni({ini.bom, linux::IniEncoding::Windows1252, out.text});
      if (ansi && linux::decodeIni(*ansi).text == out.text) {
        return ansi;
      }
    }

    return linux::encodeIni(out);
  }

  bool sameName(const QString& a, const QString& b)
  {
    return a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
  }

  // section name of a "[name]" line; the closing bracket isn't needed, as on Windows
  std::optional<QString> sectionName(const QString& line)
  {
    const QString t = line.trimmed();
    if (!t.startsWith('[')) {
      return std::nullopt;
    }

    const qsizetype end = t.indexOf(']');
    return end < 0 ? t.mid(1) : t.mid(1, end - 1);
  }

  // position of '=' in a "key=value" line, -1 for other lines
  qsizetype keySeparator(const QString& line)
  {
    const QString t = line.trimmed();
    if (t.isEmpty() || t.startsWith(';') || t.startsWith('[')) {
      return -1;
    }

    return line.indexOf('=');
  }

  void insertLine(IniFile& ini, std::size_t index, const QString& text)
  {
    // the line before the new one may be the last one of the file, without ending
    if (index > 0 && ini.lines[index - 1].terminator.isEmpty()) {
      ini.lines[index - 1].terminator = ini.eol;
    }

    ini.lines.insert(ini.lines.begin() + static_cast<std::ptrdiff_t>(index),
                     Line{text, ini.eol});
  }

  void apply(IniFile& ini, const QString& app, const QString* key, const QString* value)
  {
    // [first, last) lines of the section, header included
    std::optional<std::size_t> first;
    std::size_t last = ini.lines.size();

    for (std::size_t i = 0; i < ini.lines.size(); ++i) {
      const auto name = sectionName(ini.lines[i].text);
      if (!name) {
        continue;
      }

      if (first) {
        last = i;
        break;
      }

      if (sameName(*name, app)) {
        first = i;
      }
    }

    if (!key) {
      // remove the section
      if (first) {
        ini.lines.erase(ini.lines.begin() + static_cast<std::ptrdiff_t>(*first),
                        ini.lines.begin() + static_cast<std::ptrdiff_t>(last));
      }
      return;
    }

    if (!first) {
      if (value) {
        insertLine(ini, ini.lines.size(), "[" + app + "]");
        insertLine(ini, ini.lines.size(), *key + "=" + *value);
      }
      return;
    }

    std::size_t lastContent = *first;
    for (std::size_t i = *first + 1; i < last; ++i) {
      auto& line = ini.lines[i];

      if (!line.text.trimmed().isEmpty()) {
        lastContent = i;
      }

      const qsizetype sep = keySeparator(line.text);
      if (sep < 0 || !sameName(line.text.left(sep), *key)) {
        continue;
      }

      if (!value) {
        ini.lines.erase(ini.lines.begin() + static_cast<std::ptrdiff_t>(i));
        return;
      }

      // keep the indentation and the existing spelling of the key
      QString existing = line.text.left(sep);
      while (!existing.isEmpty() && existing.back().isSpace()) {
        existing.chop(1);
      }

      line.text = existing + "=" + *value;
      return;
    }

    if (value) {
      insertLine(ini, lastContent + 1, *key + "=" + *value);
    }
  }

  bool writeValue(const QByteArray& path, const QString& app, const QString* key,
                  const QString* value)
  {
    const auto data = readFile(path);
    if (!data) {
      return false;
    }

    auto ini = parse(*data);
    if (!ini) {
      return false;
    }

    apply(*ini, app, key, value);

    const auto out = serialize(*ini);
    if (!out) {
      log::error("the encoding of '{}' can't represent the new value of '{}' in [{}]",
                 QFile::decodeName(path), key ? *key : QString(), app);
      errno = EILSEQ;
      return false;
    }

    return writeFile(path, *out);
  }

  // whether a write failure is due to the equivalent of the read-only attribute, and
  // the file's permissions
  std::optional<mode_t> readOnlyMode(const QByteArray& path)
  {
    struct stat st;
    if (::stat(path.constData(), &st) != 0) {
      return std::nullopt;
    }

    if (!S_ISREG(st.st_mode) || st.st_uid != ::geteuid() || (st.st_mode & S_IWUSR)) {
      return std::nullopt;
    }

    return st.st_mode & 07777;
  }

  // the dialog of registry.cpp, only with a GUI
  bool askToClearReadOnly(const QString& fileName, QMessageBox::StandardButton* result)
  {
    if (!qobject_cast<QApplication*>(QCoreApplication::instance())) {
      return false;
    }

    QFileInfo fileInfo(fileName);

    *result = MOBase::TaskDialog(qApp->activeModalWidget(),
                                 QObject::tr("INI file is read-only"))
                  .main(QObject::tr("INI file is read-only"))
                  .content(QObject::tr("Mod Organizer is attempting to write to \"%1\" "
                                       "which is currently set to read-only.")
                               .arg(fileInfo.fileName()))
                  .icon(QMessageBox::Warning)
                  .button({QObject::tr("Clear the read-only flag"), QMessageBox::Yes})
                  .button({QObject::tr("Allow the write once"),
                           QObject::tr("The file will be set to read-only again."),
                           QMessageBox::Ignore})
                  .button({QObject::tr("Skip this file"), QMessageBox::No})
                  .remember("clearReadOnly", fileInfo.fileName())
                  .exec();

    return true;
  }

}  // namespace

bool WriteRegistryValue(LPCWSTR appName, LPCWSTR keyName, LPCWSTR value,
                        LPCWSTR fileName)
{
  if (!appName || !fileName) {
    errno = EINVAL;
    return false;
  }

  const QString file = QString::fromWCharArray(fileName);
  const QString app  = QString::fromWCharArray(appName);
  const QString key  = keyName ? QString::fromWCharArray(keyName) : QString();
  const QString val  = value ? QString::fromWCharArray(value) : QString();

  const QByteArray path   = QFile::encodeName(file);
  const QString* keyPtr   = keyName ? &key : nullptr;
  const QString* valuePtr = value ? &val : nullptr;

  if (writeValue(path, app, keyPtr, valuePtr)) {
    return true;
  }

  if (errno != EACCES) {
    return false;
  }

  const auto mode                    = readOnlyMode(path);
  QMessageBox::StandardButton result = QMessageBox::No;
  if (!mode || !askToClearReadOnly(file, &result)) {
    errno = EACCES;
    return false;
  }

  bool success = false;

  // clear the read-only flag if requested
  if (result & (QMessageBox::Yes | QMessageBox::Ignore)) {
    if (::chmod(path.constData(), *mode | S_IWUSR) == 0) {
      success = writeValue(path, app, keyPtr, valuePtr);
    }
  }

  // set the read-only flag if requested
  if (result == QMessageBox::Ignore) {
    const int e = errno;
    ::chmod(path.constData(), *mode);
    errno = e;
  }

  if (!success && result == QMessageBox::No) {
    errno = EACCES;
  }

  return success;
}

}  // namespace MOBase
