// Mod Organizer as the handler of nxm:// and modl:// links (nxmhandler_linux.h, spec of
// Phase 4a, section 4).

#include "nxmhandler_linux.h"

#include "appimage_linux.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#include <uibase/log.h>
#include <uibase/versioning.h>

#include "../shared/util.h"

#include <memory>
#include <optional>
#include <stdexcept>

namespace nxmhandler
{
namespace
{
  using Next = std::function<void(bool ok, const QString& out, const QString& error)>;

  // starts `c`; `next` gets its trimmed stdout when it exits with 0, or the cause of
  // the failure (could not start, exit code and stderr, crash)
  void run(const vfsbridge::Command& c, Next next)
  {
    auto* p          = new QProcess(QCoreApplication::instance());
    const auto shown = (QStringList{c.program} + c.arguments).join(' ');

    QObject::connect(
        p, &QProcess::errorOccurred, p, [p, next, shown](QProcess::ProcessError e) {
          // finished() reports the other errors
          if (e != QProcess::FailedToStart) {
            return;
          }
          next(false, {},
               QStringLiteral("cannot run %1: %2").arg(shown, p->errorString()));
          p->deleteLater();
        });

    QObject::connect(p, &QProcess::finished, p,
                     [p, next, shown](int code, QProcess::ExitStatus status) {
                       const auto out =
                           QString::fromUtf8(p->readAllStandardOutput()).trimmed();
                       const auto err =
                           QString::fromUtf8(p->readAllStandardError()).trimmed();

                       if (status != QProcess::NormalExit) {
                         next(false, {}, QStringLiteral("%1 crashed").arg(shown));
                       } else if (code != 0) {
                         next(false, {},
                              QStringLiteral("%1 exited with %2%3")
                                  .arg(shown)
                                  .arg(code)
                                  .arg(err.isEmpty() ? QString() : ": " + err));
                       } else {
                         next(true, out, {});
                       }

                       p->deleteLater();
                     });

    p->start(c.program, c.arguments);
  }

  // `done` from the event loop, never from inside the caller
  void finish(const Done& done, bool ok, const QString& message)
  {
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [done, ok, message] {
          done(ok, message);
        },
        Qt::QueuedConnection);
  }

  bool writeFile(const QString& path, const QString& content, QString& error)
  {
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
      error = QStringLiteral("cannot create %1").arg(QFileInfo(path).absolutePath());
      return false;
    }

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(content.toUtf8()) < 0 || !f.commit()) {
      error = QStringLiteral("cannot write %1: %2").arg(path, f.errorString());
      return false;
    }

    MOBase::log::debug("wrote {}", path);
    return true;
  }

  bool writeDesktopFile(const QString& content, QString& error)
  {
    return writeFile(desktopFilePath(), content, error);
  }

  // the desktop file of all the handlers: only the name, the comment, the argument that
  // takes the link or file and the MIME type differ
  QString desktopFile(const Environment& env, const QString& name,
                      const QString& comment, const QString& arg,
                      const QString& mimeType, bool noDisplay)
  {
    QStringList quoted;
    for (const auto& a : launcher(env)) {
      quoted.append(quoteExecArgument(a));
    }

    // string escapes of the file (applied before the quoting rules when read)
    QString exec = quoted.join(' ') + " " + arg;
    exec.replace("\\", "\\\\")
        .replace("\n", "\\n")
        .replace("\t", "\\t")
        .replace("\r", "\\r");

    return QStringLiteral("[Desktop Entry]\n"
                          "Type=Application\n"
                          "Name=%1\n"
                          "Comment=%2\n"
                          "Exec=%3\n"
                          "Terminal=false\n"
                          "%4"
                          "MimeType=%5;\n"
                          "%6=%7\n")
        .arg(name, comment, exec,
             noDisplay ? QStringLiteral("NoDisplay=true\n") : QString(), mimeType,
             QString::fromLatin1(VersionKey), env.version);
  }

  // the content of `path`, empty when it cannot be read
  QString readFile(const QString& path)
  {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
      return {};
    }
    return QString::fromUtf8(f.readAll());
  }

  // whether the desktop file at `path` must be written again without force, with the
  // reason logged when it is kept
  bool needsRewrite(const QString& path, const QString& runningVersion)
  {
    const auto current = readFile(path);
    const auto program = desktopFileTarget(current);

    if (shouldRewrite(current, programExists(program), runningVersion)) {
      return true;
    }

    MOBase::log::debug("{} kept: version {} ({} running), {} still exists", path,
                       desktopFileVersion(current), runningVersion, program);
    return false;
  }

  // the value of `key` in the [Desktop Entry] group, raw
  QString desktopEntryValue(const QString& content, const QString& key)
  {
    bool inEntry = false;

    for (const auto& rawLine : content.split('\n')) {
      const auto line = rawLine.trimmed();
      if (line.startsWith('[')) {
        inEntry = (line == QLatin1String("[Desktop Entry]"));
        continue;
      }
      if (!inEntry) {
        continue;
      }

      const auto eq = line.indexOf('=');
      if (eq > 0 && line.left(eq).trimmed() == key) {
        return line.mid(eq + 1).trimmed();
      }
    }

    return {};
  }

  // the string escapes of the Desktop Entry Specification undone
  QString unescapeString(const QString& value)
  {
    QString out;
    for (qsizetype i = 0; i < value.size(); ++i) {
      const QChar c = value[i];
      if (c != '\\' || i + 1 == value.size()) {
        out += c;
        continue;
      }

      const QChar n = value[++i];
      if (n == 's') {
        out += ' ';
      } else if (n == 'n') {
        out += '\n';
      } else if (n == 't') {
        out += '\t';
      } else if (n == 'r') {
        out += '\r';
      } else if (n == '\\') {
        out += '\\';
      } else {
        out += '\\';
        out += n;
      }
    }
    return out;
  }

  // a version of a desktop file or of Mod Organizer, nullopt when it cannot be parsed
  std::optional<MOBase::Version> parseVersion(const QString& s)
  {
    using MOBase::Version;

    for (const auto mode : {Version::ParseMode::MO2, Version::ParseMode::SemVer}) {
      try {
        return Version::parse(s, mode);
      } catch (...) {
      }
    }
    return std::nullopt;
  }

  // the registration of .mo2list files; never fails, `done` is called when it ends
  void registerMo2list(bool force, const std::function<void()>& done)
  {
    QString content, version;
    vfsbridge::Command query;

    try {
      const auto env = currentEnvironment();
      version        = env.version;
      content        = mo2listDesktopFileContent(env);
      query          = mo2listQueryCommand();
    } catch (const std::exception& e) {
      MOBase::log::warn("cannot register Mod Organizer for .mo2list files: {}",
                        e.what());
      done();
      return;
    }

    // the query first, so that nothing is written on a host without xdg-mime
    run(query, [force, content, version, done](bool ok, const QString& current,
                                               const QString& queryError) {
      if (!ok) {
        MOBase::log::warn("cannot register Mod Organizer for .mo2list files: {}",
                          queryError);
        done();
        return;
      }

      // the default handler is set after the MIME database is updated, with the same
      // rule as nxm links (nothing to do when it is already ours)
      const bool setIt = decide(current, force) == Action::WriteFileAndSetDefault;

      // our desktop file, whoever the default is, with the rule of nxm links; the MIME
      // package names no program and is always written
      const bool writeDesktop =
          setIt || needsRewrite(mo2listDesktopFilePath(), version);

      QString error;
      if ((writeDesktop && !writeFile(mo2listDesktopFilePath(), content, error)) ||
          !writeFile(mo2listMimePackagePath(), mo2listMimeXml(), error)) {
        MOBase::log::warn("cannot register Mod Organizer for .mo2list files: {}",
                          error);
        done();
        return;
      }

      if (!setIt) {
        MOBase::log::debug(".mo2list files are handled by {}, not changed", current);
      }

      auto setDefault = [setIt, done] {
        if (!setIt) {
          done();
          return;
        }

        vfsbridge::Command set;
        try {
          set = mo2listSetDefaultCommand();
        } catch (const std::exception& e) {
          MOBase::log::warn("cannot register Mod Organizer for .mo2list files: {}",
                            e.what());
          done();
          return;
        }

        run(set, [done](bool ok, const QString&, const QString& error) {
          if (!ok) {
            MOBase::log::warn("cannot register Mod Organizer for .mo2list files: {}",
                              error);
          }
          done();
        });
      };

      vfsbridge::Command update;
      try {
        update = updateMimeDatabaseCommand(mimeDir());
      } catch (const std::exception& e) {
        MOBase::log::warn("update-mime-database not run: {}", e.what());
        setDefault();
        return;
      }

      run(update, [setDefault](bool ok, const QString&, const QString& error) {
        if (!ok) {
          // the menu entry keeps working without it
          MOBase::log::warn("update-mime-database failed, .mo2list files may not be "
                            "recognized until the MIME database is updated: {}",
                            error);
        }
        setDefault();
      });
    });
  }

  // brings the desktop file of modl links up to date when the user has registered them
  // (registerModlHandler() wrote it), so that it follows an AppImage that was moved;
  // the default handler is not changed
  void updateModlFile()
  {
    if (!QFileInfo::exists(modlDesktopFilePath())) {
      return;
    }

    try {
      const auto env = currentEnvironment();
      QString error;
      if (needsRewrite(modlDesktopFilePath(), env.version) &&
          !writeFile(modlDesktopFilePath(), modlDesktopFileContent(env), error)) {
        MOBase::log::warn("cannot update the handler of modl links: {}", error);
      }
    } catch (const std::exception& e) {
      MOBase::log::warn("cannot update the handler of modl links: {}", e.what());
    }
  }

  // update-desktop-database (failure only logged), then `done`
  void updateDatabase(const Done& done)
  {
    vfsbridge::Command c;
    try {
      c = updateDatabaseCommand(applicationsDir());
    } catch (const std::exception& e) {
      MOBase::log::debug("update-desktop-database not run: {}", e.what());
      finish(done, true, {});
      return;
    }

    run(c, [done](bool ok, const QString&, const QString& error) {
      if (!ok) {
        MOBase::log::debug("{}", error);
      }
      done(true, {});
    });
  }
}  // namespace

Environment currentEnvironment()
{
  Environment e;
  e.appImage    = appimage::info().appImage;
  e.containerId = qEnvironmentVariable("CONTAINER_ID");
  e.inContainer = vfsbridge::mode() == vfsbridge::Mode::Host;
  e.executable  = QCoreApplication::applicationFilePath();
  e.version     = MOShared::createVersionInfo().string();
  return e;
}

QString quoteExecArgument(const QString& arg)
{
  static const QString reserved = QStringLiteral(" \t\n\"'\\><~|&;$*?#()`");

  QString escaped;
  bool quote = arg.isEmpty();

  for (const QChar c : arg) {
    if (reserved.contains(c)) {
      quote = true;
    }
    if (c == '"' || c == '`' || c == '$' || c == '\\') {
      escaped += '\\';
    }
    escaped += c;
  }

  escaped.replace("%", "%%");

  return quote ? '"' + escaped + '"' : escaped;
}

QStringList launcher(const Environment& env)
{
  if (!env.appImage.isEmpty()) {
    return {env.appImage};
  }

  if (env.inContainer) {
    if (env.containerId.isEmpty()) {
      throw std::runtime_error(
          "cannot register the nxm handler from this container: CONTAINER_ID is not "
          "set (only distrobox is supported)");
    }
    return {"distrobox", "enter", env.containerId, "--", env.executable};
  }

  return {env.executable};
}

QString desktopFileContent(const Environment& env)
{
  return desktopFile(env, QStringLiteral("Mod Organizer 2 (nxm links)"),
                     QStringLiteral("Download Nexus Mods links with Mod Organizer 2"),
                     QStringLiteral("%u"), QString::fromLatin1(MimeType), true);
}

QString modlDesktopFileContent(const Environment& env)
{
  return desktopFile(
      env, QStringLiteral("Mod Organizer 2 (modl links)"),
      QStringLiteral("Download mods from modl links with Mod Organizer 2"),
      QStringLiteral("%u"), QString::fromLatin1(ModlMimeType), true);
}

QString mo2listDesktopFileContent(const Environment& env)
{
  return desktopFile(env, QStringLiteral("Mod Organizer 2 (modlists)"),
                     QStringLiteral("Import .mo2list modlists with Mod Organizer 2"),
                     QStringLiteral("%f"), QString::fromLatin1(Mo2listMimeType), false);
}

QString desktopFileVersion(const QString& content)
{
  return desktopEntryValue(content, QString::fromLatin1(VersionKey));
}

QStringList desktopFileArguments(const QString& content)
{
  const auto exec = unescapeString(desktopEntryValue(content, QStringLiteral("Exec")));

  QStringList arguments;
  qsizetype i = 0;

  while (i < exec.size()) {
    if (exec[i] == ' ' || exec[i] == '\t') {
      ++i;
      continue;
    }

    QString argument;
    if (exec[i] == '"') {
      // the inverse of quoteExecArgument(): \", \`, \$ and \\ are the character
      for (++i; i < exec.size() && exec[i] != '"'; ++i) {
        if (exec[i] == '\\' && i + 1 < exec.size()) {
          ++i;
        }
        argument += exec[i];
      }
      // the closing quote
      ++i;
    } else {
      for (; i < exec.size() && exec[i] != ' ' && exec[i] != '\t'; ++i) {
        argument += exec[i];
      }
    }

    arguments.append(argument.replace("%%", "%"));
  }

  return arguments;
}

QString desktopFileProgram(const QString& content)
{
  const auto arguments = desktopFileArguments(content);
  return arguments.isEmpty() ? QString() : arguments.front();
}

QString desktopFileTarget(const QString& content)
{
  const auto arguments = desktopFileArguments(content);
  if (arguments.isEmpty()) {
    return {};
  }

  // distrobox enter <container> -- <executable>: distrobox is on the host, not in the
  // container, and what can go missing is the executable
  if (QFileInfo(arguments.front()).fileName() == QLatin1String("distrobox")) {
    const auto separator = arguments.indexOf(QStringLiteral("--"));
    return (separator >= 0 && separator + 1 < arguments.size())
               ? arguments[separator + 1]
               : QString();
  }

  return arguments.front();
}

bool shouldRewrite(const QString& content, bool programExists,
                   const QString& runningVersion)
{
  if (content.isEmpty() || !programExists) {
    return true;
  }

  const auto written = desktopFileVersion(content);
  const auto stored  = parseVersion(written);
  if (!stored) {
    // written before the key existed, or garbage: older
    return true;
  }

  const auto running = parseVersion(runningVersion);
  if (!running) {
    // a version string of this build that cannot be parsed: only a different one is
    // written again
    return written != runningVersion;
  }

  return *stored < *running;
}

bool programExists(const QString& program)
{
  if (program.isEmpty()) {
    return false;
  }

  if (program.contains('/')) {
    return QFileInfo::exists(program);
  }

  return !QStandardPaths::findExecutable(program).isEmpty();
}

QString mo2listMimeXml()
{
  return QStringLiteral(
             "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
             "<mime-info "
             "xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
             "  <mime-type type=\"%1\">\n"
             "    <comment>Mod Organizer modlist</comment>\n"
             "    <glob pattern=\"*.mo2list\"/>\n"
             "  </mime-type>\n"
             "</mime-info>\n")
      .arg(QString::fromLatin1(Mo2listMimeType));
}

Action decide(const QString& currentDefault, bool force)
{
  if (force) {
    return Action::WriteFileAndSetDefault;
  }

  const auto current = currentDefault.trimmed();

  if (current.isEmpty()) {
    return Action::WriteFileAndSetDefault;
  }

  if (current == QLatin1String(DesktopFileName)) {
    return Action::WriteFile;
  }

  return Action::None;
}

QString applicationsDir()
{
  return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
         "/applications";
}

QString desktopFilePath()
{
  return applicationsDir() + "/" + QLatin1String(DesktopFileName);
}

QString modlDesktopFilePath()
{
  return applicationsDir() + "/" + QLatin1String(ModlDesktopFileName);
}

QString mimeDir()
{
  return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
         "/mime";
}

QString mo2listMimePackagePath()
{
  return mimeDir() + "/packages/" + QLatin1String(Mo2listMimeFileName);
}

QString mo2listDesktopFilePath()
{
  return applicationsDir() + "/" + QLatin1String(Mo2listDesktopFileName);
}

vfsbridge::Command mo2listQueryCommand()
{
  return vfsbridge::helperCommand(
      "xdg-mime", {"query", "default", QString::fromLatin1(Mo2listMimeType)});
}

vfsbridge::Command mo2listSetDefaultCommand()
{
  return vfsbridge::helperCommand(
      "xdg-mime", {"default", QString::fromLatin1(Mo2listDesktopFileName),
                   QString::fromLatin1(Mo2listMimeType)});
}

vfsbridge::Command updateMimeDatabaseCommand(const QString& dir)
{
  return vfsbridge::helperCommand("update-mime-database",
                                  {vfsbridge::hostCanonicalPath(dir)});
}

vfsbridge::Command queryCommand()
{
  return vfsbridge::helperCommand("xdg-mime",
                                  {"query", "default", QString::fromLatin1(MimeType)});
}

vfsbridge::Command setDefaultCommand()
{
  return vfsbridge::helperCommand(
      "xdg-mime",
      {"default", QString::fromLatin1(DesktopFileName), QString::fromLatin1(MimeType)});
}

vfsbridge::Command modlQueryCommand()
{
  return vfsbridge::helperCommand(
      "xdg-mime", {"query", "default", QString::fromLatin1(ModlMimeType)});
}

vfsbridge::Command modlSetDefaultCommand()
{
  return vfsbridge::helperCommand("xdg-mime",
                                  {"default", QString::fromLatin1(ModlDesktopFileName),
                                   QString::fromLatin1(ModlMimeType)});
}

vfsbridge::Command updateDatabaseCommand(const QString& dir)
{
  return vfsbridge::helperCommand("update-desktop-database",
                                  {vfsbridge::hostCanonicalPath(dir)});
}

static void registerNxm(bool force, Done done)
{
  QString content, version;
  vfsbridge::Command query;

  try {
    const auto env = currentEnvironment();
    version        = env.version;
    content        = desktopFileContent(env);
    query          = queryCommand();
  } catch (const std::exception& e) {
    finish(done, false, QString::fromStdString(e.what()));
    return;
  }

  run(query, [force, content, version, done](bool ok, const QString& current,
                                             const QString& error) {
    if (!ok) {
      done(false, error);
      return;
    }

    const auto action = decide(current, force);
    if (action == Action::None) {
      MOBase::log::debug("nxm links are handled by {}, not changed", current);
      done(true, {});
      return;
    }

    // our handler already: kept when it is of this or a newer version and its
    // program still exists (an AppImage started from another folder does not take
    // it over)
    if (action == Action::WriteFile && !needsRewrite(desktopFilePath(), version)) {
      done(true, {});
      return;
    }

    QString writeError;
    if (!writeDesktopFile(content, writeError)) {
      done(false, writeError);
      return;
    }

    if (action == Action::WriteFile) {
      done(true, {});
      return;
    }

    vfsbridge::Command set;
    try {
      set = setDefaultCommand();
    } catch (const std::exception& e) {
      done(false, QString::fromStdString(e.what()));
      return;
    }

    run(set, [done](bool ok, const QString&, const QString& error) {
      if (!ok) {
        done(false, error);
        return;
      }
      MOBase::log::debug("Mod Organizer is now the handler of nxm links");
      done(true, {});
    });
  });
}

void registerHandler(bool force, Done done)
{
  registerNxm(force, [force, done](bool ok, const QString& message) {
    if (!ok) {
      MOBase::log::warn("cannot register Mod Organizer for nxm links: {}", message);
    }

    // independent of the nxm result, which is what `done` gets
    registerMo2list(force, [done, ok, message] {
      updateModlFile();

      // once, for all the desktop files
      updateDatabase([done, ok, message](bool, const QString&) {
        done(ok, message);
      });
    });
  });
}

void registerModlHandler(Done done)
{
  QString content;
  vfsbridge::Command query, set;

  try {
    content = modlDesktopFileContent(currentEnvironment());
    query   = modlQueryCommand();
    set     = modlSetDefaultCommand();
  } catch (const std::exception& e) {
    finish(done, false, QString::fromStdString(e.what()));
    return;
  }

  // the query first, so that nothing is written on a host without xdg-mime
  run(query,
      [content, set, done](bool ok, const QString& current, const QString& queryError) {
        if (!ok) {
          done(false, queryError);
          return;
        }
        MOBase::log::debug("modl links were handled by '{}'", current);

        QString error;
        if (!writeFile(modlDesktopFilePath(), content, error)) {
          done(false, error);
          return;
        }

        run(set, [done](bool ok, const QString&, const QString& error) {
          if (!ok) {
            done(false, error);
            return;
          }
          MOBase::log::debug("Mod Organizer is now the handler of modl links");
          updateDatabase(done);
        });
      });
}

void dump()
{
  MOBase::log::debug("nxm handler:");

  try {
    const auto c = queryCommand();
    QProcess p;
    p.start(c.program, c.arguments);
    if (p.waitForFinished(5000) && p.exitStatus() == QProcess::NormalExit &&
        p.exitCode() == 0) {
      MOBase::log::debug(" . default: {}",
                         QString::fromUtf8(p.readAllStandardOutput()).trimmed());
    } else {
      MOBase::log::debug(" . default: (xdg-mime failed: {})", p.errorString());
    }
  } catch (const std::exception& e) {
    MOBase::log::debug(" . default: ({})", e.what());
  }

  QFile f(desktopFilePath());
  if (!f.open(QIODevice::ReadOnly)) {
    MOBase::log::debug(" . {}: not found", desktopFilePath());
    return;
  }

  for (const auto& line : QString::fromUtf8(f.readAll()).split('\n')) {
    if (line.startsWith("Exec=")) {
      MOBase::log::debug(" . {}: {}", desktopFilePath(), line);
    }
  }
}
}  // namespace nxmhandler
