// Linux implementation of the virtual file system connector (vfsconnector.h): the FUSE
// file system of the mo2-vfs program.
//
// mo2-vfs is started through vfsbridge::helperCommand() (on the host when Mod Organizer
// is in a container); the mount table is the helper's (`--list-mounts`), not this
// process'.
//
// updateMapping() and updateParams() only keep what they are given; activate() starts
// mo2-vfs (once; it is kept for the next activations) and mounts the file system, or
// updates it if it is mounted (once per run: an update sent by updateMapping() while
// mounted is not repeated by the activate() that follows it). spawn() starts a program
// through the helper, which runs it where the helper runs (the host, when Mod
// Organizer is in a container); the exit codes come from the exited events
// (exitcodes_linux.h). The program of an activation is not started when the helper
// was lost after it (a new helper would run it without the file system), and a mount
// that a lost helper left behind is cleaned up before the next one, never mounted over
// (also when spawn() started a new helper meanwhile). The paths of the mappings are
// disk paths; the ones built by OrganizerCore::fileMapping() from the data tree and
// the ones given by plugins (local saves, file mappers) may use backslashes, which are
// converted to slashes here (MOShared::normalizeSeparators()).

#include "../shared/appconfig.h"
#include "../shared/util.h"
#include "../vfsconnector.h"
#include "exitcodes_linux.h"
#include "vfsbridge_linux.h"
#include "vfsclient_linux.h"
#include "vfstimeouts_linux.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QProcess>
#include <QTimer>
#include <algorithm>
#include <functional>
#include <optional>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

using namespace MOBase;

namespace
{
using namespace std::chrono_literals;

// the mo2-vfs program: MO2_VFS_BINARY, or the one next to the executable
QString vfsBinary()
{
  const auto env = qEnvironmentVariable("MO2_VFS_BINARY");
  if (!env.isEmpty()) {
    return env;
  }

  return QCoreApplication::applicationDirPath() + "/mo2-vfs";
}

// runs `mo2-vfs --cleanup`; returns the roots that could not be unmounted
QStringList cleanupStaleMounts()
{
  const auto binary = vfsBinary();

  QProcess process;
  process.setProcessChannelMode(QProcess::SeparateChannels);

  try {
    const auto cmd = vfsbridge::helperCommand(binary, {"--cleanup"});
    process.start(cmd.program, cmd.arguments);
  } catch (const std::exception& e) {
    log::warn("cannot clean up stale mounts: {}", e.what());
    return {};
  }

  if (!process.waitForStarted(5000)) {
    log::warn("cannot run {} --cleanup: {}", binary, process.errorString());
    return {};
  }

  process.closeWriteChannel();

  if (!process.waitForFinished(10000)) {
    log::warn("{} --cleanup did not finish in time", binary);
    process.kill();
    process.waitForFinished(2000);
    return {};
  }

  QStringList stale;

  for (const auto& line : process.readAllStandardOutput().split('\n')) {
    const auto doc = QJsonDocument::fromJson(line.trimmed());
    if (!doc.isObject()) {
      continue;
    }

    const auto o = doc.object();
    if (!o.value("ok").toBool()) {
      const auto root = o.value("root").toString();
      log::warn("stale mount {} could not be unmounted: {}", root,
                o.value("error").toString());
      stale.push_back(root);
    }
  }

  return stale;
}

QString logLevelName(log::Levels level)
{
  switch (level) {
  case log::Debug:
    return "debug";
  case log::Warning:
    return "warn";
  case log::Error:
    return "error";
  case log::Info:
  default:
    return "info";
  }
}

QJsonArray toJson(const QStringList& list)
{
  QJsonArray a;
  for (const auto& s : list) {
    a.push_back(s);
  }
  return a;
}

// the roots listed by `mo2-vfs --list-mounts` (its line {"roots":[...]}); nothing when
// there is no such line
std::optional<QStringList> parseMountedRoots(const QByteArray& output)
{
  for (const auto& line : output.split('\n')) {
    const auto doc = QJsonDocument::fromJson(line.trimmed());
    if (!doc.isObject() || !doc.object().contains("roots")) {
      continue;
    }

    QStringList roots;
    for (const auto& r : doc.object().value("roots").toArray()) {
      roots.push_back(r.toString());
    }

    return roots;
  }

  return std::nullopt;
}

// runs `mo2-vfs --kill-helper` where the helper runs (the host), which ends exactly
// that process, if it still is the same one, and waits for its end
void killRemoteHelper(const VfsClient::RemoteHelper& helper)
{
  const auto binary = vfsBinary();

  QProcess process;
  process.setProcessChannelMode(QProcess::SeparateChannels);

  try {
    const auto cmd =
        vfsbridge::helperCommand(binary, {"--kill-helper", QString::number(helper.pid),
                                          QString::number(helper.startTime)});
    process.start(cmd.program, cmd.arguments);
  } catch (const std::exception& e) {
    log::warn("cannot end mo2-vfs {}: {}", helper.pid, e.what());
    return;
  }

  if (!process.waitForStarted(5000)) {
    log::warn("cannot run {} --kill-helper: {}", binary, process.errorString());
    return;
  }

  process.closeWriteChannel();

  if (!process.waitForFinished(10000)) {
    log::warn("{} --kill-helper did not finish in time", binary);
    process.kill();
    process.waitForFinished(2000);
    return;
  }

  if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
    log::warn("mo2-vfs {} could not be ended: {}", helper.pid,
              QString::fromUtf8(process.readAllStandardError()).trimmed());
  }
}

// the mo2-vfs mount points of the mount namespace of the helper (`mo2-vfs
// --list-mounts`: on the host, when Mod Organizer is in a container); nothing when the
// mount table could not be read
std::optional<QStringList> mountedRoots()
{
  const auto binary = vfsBinary();

  QProcess process;
  process.setProcessChannelMode(QProcess::SeparateChannels);

  try {
    const auto cmd = vfsbridge::helperCommand(binary, {"--list-mounts"});
    process.start(cmd.program, cmd.arguments);
  } catch (const std::exception& e) {
    log::warn("cannot list the mounts: {}", e.what());
    return std::nullopt;
  }

  if (!process.waitForStarted(5000)) {
    log::warn("cannot run {} --list-mounts: {}", binary, process.errorString());
    return std::nullopt;
  }

  process.closeWriteChannel();

  if (!process.waitForFinished(10000)) {
    log::warn("{} --list-mounts did not finish in time", binary);
    process.kill();
    process.waitForFinished(2000);
    return std::nullopt;
  }

  if (auto roots = parseMountedRoots(process.readAllStandardOutput())) {
    return roots;
  }

  log::warn("{} --list-mounts did not list the mounts: {}", binary,
            QString::fromUtf8(process.readAllStandardError()).trimmed());
  return std::nullopt;
}
}  // namespace

class LinuxVfsConnector : public VfsConnector
{
public:
  explicit LinuxVfsConnector(QStringList stale) : m_stale(std::move(stale))
  {
    QObject::connect(&m_recheck, &QTimer::timeout, &m_context, [this] {
      recheckLeftMounts();
    });
  }

  // a recheck that is running is killed, without its callbacks; the helper ends (and
  // unmounts) by itself: at once, or, without waiting for it here, when the last
  // program that uses the mount ends
  ~LinuxVfsConnector() override
  {
    m_recheck.stop();

    if (m_recheckProcess != nullptr) {
      m_recheckProcess->disconnect();
      m_recheckProcess->kill();
      m_recheckProcess->waitForFinished(2000);
      delete m_recheckProcess;
      m_recheckProcess = nullptr;
    }

    resetClient();
  }

  void updateMapping(const MappingType& mapping) override
  {
    m_mapping.clear();
    m_mapping.reserve(mapping.size());

    for (const auto& m : mapping) {
      m_mapping.push_back({MOShared::normalizeSeparators(m.source),
                           MOShared::normalizeSeparators(m.destination), m.isDirectory,
                           m.createTarget});
    }

    log::debug("{} mappings kept", m_mapping.size());

    if (m_active) {
      // the mounted file system follows the mappings (also called from the refresh
      // and profile code, which don't expect an exception)
      try {
        send(mappingRequest("update"), vfsMountTimeout());
        m_mappingSent = true;
      } catch (const std::exception& e) {
        m_mappingSent = false;
        log::error("cannot update the virtual file system: {}", e.what());
      }
    } else {
      m_mappingSent = false;
    }
  }

  void updateParams(log::Levels logLevel, env::CoreDumpTypes, const QString&,
                    std::chrono::seconds, QString, const QStringList& skipFileSuffixes,
                    const QStringList& skipDirectories) override
  {
    // the crash dumps, spawn delay and blacklisted executables are those of usvfs
    m_logLevel         = logLevel;
    m_skipFileSuffixes = skipFileSuffixes;
    m_skipDirectories  = skipDirectories;
  }

  void updateForcedLibraries(
      const QList<ExecutableForcedLoadSetting>& forcedLibraries) override
  {
    // forced libraries are DLLs injected by usvfs into the started programs
    if (!forcedLibraries.isEmpty()) {
      log::debug("forced libraries are not supported on Linux, {} ignored",
                 forcedLibraries.size());
    }
  }

  QString name() const override { return "mo2-vfs"; }

  QStringList staleMounts() const override { return m_stale; }

  // while it runs, the file system counts as active (isActive()): a refresh started
  // from the event loops of the requests must not walk a mount as it comes up
  void activate() override
  {
    const bool wasActivating = std::exchange(m_activating, true);

    try {
      doActivate();
    } catch (...) {
      m_activating      = wasActivating;
      m_mountedForSpawn = false;

      // what was deferred while activating (and a deactivation that was not delivered)
      // is still news
      m_pendingDeactivation = true;
      queueDeactivatedCallback();
      throw;
    }

    m_activating = wasActivating;

    // the next spawn() is the program of this mount
    m_mountedForSpawn = true;
  }

  void checkResponsive() override
  {
    if (m_active) {
      try {
        // send() handles a helper that doesn't answer (helperLost())
        send(QJsonObject{{"op", "status"}},
             std::min<std::chrono::milliseconds>(vfsMountTimeout(), 10s));
        return;
      } catch (const std::exception& e) {
        // the caller tells the user: not told again after the next run
        const auto why = takeLostReason();
        throw std::runtime_error(why.isEmpty() ? std::string(e.what())
                                               : why.toStdString());
      }
    }

    // a helper known to have stopped answering that still runs: its mount hangs until
    // it is gone (one that ended leaves a mount that fails at once, which activate()
    // cleans up)
    if (m_leftMounted.isEmpty() || !m_client || m_client->running() ||
        m_client->exited()) {
      return;
    }

    const auto mounted = mountedRoots();
    for (const auto& root : m_leftMounted) {
      if (!mounted || mounted->contains(root)) {
        throw std::runtime_error(
            "mo2-vfs stopped answering and the virtual file system is still mounted "
            "on " +
            m_leftMounted.join(", ").toStdString() +
            "; close the programs that use it and run fusermount3 -uz on it");
      }
    }
  }

  void watchProcessGroup(qint64 pgid) override
  {
    if (!m_active) {
      return;
    }

    QJsonObject r;
    r["op"]   = "watch";
    r["pgid"] = pgid;

    try {
      send(r, 10s);
      ++m_watched;
    } catch (const std::exception& e) {
      log::error("cannot watch process group {}: {}", pgid, e.what());
    }
  }

  void releaseIfIdle() override
  {
    if (!m_active || m_watched > 0) {
      return;
    }

    try {
      send(QJsonObject{{"op", "unmount"}}, 10s);
    } catch (const std::exception& e) {
      log::error("cannot unmount the virtual file system: {}", e.what());
      return;
    }

    deactivated();
  }

  // also while activating, and while a mount that could not be unmounted is left
  // (the data directory would not show the game's own files)
  bool isActive() const override
  {
    return m_active || m_activating || !m_leftMounted.isEmpty();
  }

  // the ends of the programs of a helper that was lost are not known: they count as
  // running until its mount is gone, which such a helper doesn't unmount either
  bool keptByPrograms() const override
  {
    return (m_active || !m_leftMounted.isEmpty()) && !m_programs.empty();
  }

  QString takeLostReason() override { return std::exchange(m_lostReason, {}); }

  bool waitInactive(std::chrono::milliseconds timeout) override
  {
    QEventLoop loop;
    QTimer tick;
    QTimer deadline;

    deadline.setSingleShot(true);

    QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
      if (!isActive()) {
        loop.quit();
      }
    });
    QObject::connect(&deadline, &QTimer::timeout, &loop, &QEventLoop::quit);

    if (!isActive()) {
      return true;
    }

    tick.start(20);
    deadline.start(static_cast<int>(timeout.count()));
    loop.exec();

    return !isActive();
  }

  void setDeactivatedCallback(std::function<void()> f) override
  {
    m_deactivated = std::move(f);
  }

  void setLostCallback(std::function<void()> f) override
  {
    m_lostCallback = std::move(f);
  }

  qint64 spawn(const VfsSpawnRequest& request) override
  {
    // the program expects the virtual file system: activate() mounted it for this
    // program, or it is mounted (or being mounted)
    const bool hooked =
        std::exchange(m_mountedForSpawn, false) || m_active || m_activating;

    if (m_client && !m_client->running()) {
      helperLost("mo2-vfs is not running");
      resetClient();

      if (hooked) {
        // a new helper would start it without the virtual file system: it would see,
        // and write to, the real data directory
        const auto why = takeLostReason();
        throw std::runtime_error(
            "the virtual file system was lost before the program started" +
            (why.isEmpty() ? std::string() : ": " + why.toStdString()));
      }
    }

    if (!m_client) {
      // a program that runs without the virtual file system still runs where the
      // helper runs (the host)
      start();
    }

    QJsonObject env;
    for (const auto& e : request.environment) {
      const auto eq   = e.indexOf('=');
      env[e.left(eq)] = e.mid(eq + 1);  // validated by the caller (ProtonLauncher)
    }

    QJsonObject r;
    r["op"]   = "spawn";
    r["argv"] = toJson(request.argv);
    r["env"]  = env;
    r["cwd"]  = request.workingDirectory;
    if (!request.winePrefix.isEmpty()) {
      r["wineprefix"] = request.winePrefix;
    }
    if (!request.output.isEmpty()) {
      r["output"] = request.output;
    }

    log::debug("spawn {} in '{}', env {}", request.argv.join(' '),
               request.workingDirectory, request.environment.join(' '));

    const auto reply = send(r, 10s);
    const auto pid   = reply.value("pid").toInteger();

    if (pid <= 0) {
      throw std::runtime_error("mo2-vfs did not give the pid of the program");
    }

    if (m_active) {
      // its process group keeps the mount: releaseIfIdle() must not unmount
      ++m_watched;
      m_programs.insert(pid);
    }

    return pid;
  }

  void kill(qint64 pid) override
  {
    if (!m_client || !m_client->running()) {
      throw std::runtime_error("mo2-vfs is not running");
    }

    QJsonObject r;
    r["op"]  = "kill";
    r["pid"] = pid;

    log::debug("asking mo2-vfs to end {}", pid);
    send(r, 10s);
  }

  std::vector<qint64> runningPrograms() override
  {
    if (!m_client || !m_client->running()) {
      return {};
    }

    try {
      std::vector<qint64> pids;
      for (const auto& p :
           send(QJsonObject{{"op", "status"}}, 10s).value("processes").toArray()) {
        pids.push_back(p.toInteger());
      }
      return pids;
    } catch (const std::exception& e) {
      log::error("cannot ask mo2-vfs for its programs: {}", e.what());
      return {};
    }
  }

private:
  void doActivate()
  {
    if (m_client && !m_client->running()) {
      helperLost("mo2-vfs is not running");

      // one that stopped answering but still runs may hold the mount of a running
      // program: kept until its mount is gone (dropLostHelper() below)
      if (m_client->exited()) {
        m_client.reset();
      }
    }

    // a recheck that runs (recheckLeftMounts()) ends first, so that its `--cleanup`
    // never runs next to the one below nor next to a new mount of the same roots; its
    // callbacks run as it ends and see the state as it is then
    waitForRecheck();

    // a helper that ended abnormally may have left its mount behind; also when a
    // helper runs again (started by spawn() for a program without the virtual file
    // system): it must never be mounted over
    if (!m_active && (m_cleanupNeeded || !m_leftMounted.isEmpty())) {
      cleanupLeftMounts();

      if (!m_leftMounted.isEmpty()) {
        throw std::runtime_error(
            "the virtual file system of an earlier mount is still mounted on " +
            m_leftMounted.join(", ").toStdString() +
            " and cannot be unmounted; close the programs that use it and run "
            "fusermount3 -uz on it");
      }
    }

    // nothing of a lost helper is mounted any more; one that still ran was killed: the
    // cleanup above ran while it was alive and left its state file, which a later
    // cleanup would take for that of a dead helper, unmounting the same roots under the
    // new mount; cleaned up now, nothing of it is mounted, so nothing is unmounted
    if (dropLostHelper()) {
      cleanupStaleMounts();
    }

    // a new helper has nothing mounted (m_active is false): `mount`, never `update`
    if (!m_client) {
      start();
    }

    if (m_active) {
      // one update per run: updateMapping() already sent these mappings
      if (!std::exchange(m_mappingSent, false)) {
        send(mappingRequest("update"), vfsMountTimeout());
      }
      return;
    }

    // callbacks queued for earlier deactivations are history, even if they are
    // delivered while the mount request waits
    ++m_generation;

    const auto reply = send(mappingRequest("mount"), vfsMountTimeout());

    m_roots.clear();
    for (const auto& r : reply.value("roots").toArray()) {
      m_roots.push_back(r.toString());
    }

    m_active              = true;
    m_mappingSent         = false;
    m_watched             = 0;
    m_pendingDeactivation = false;
    m_programs.clear();
    m_leftMounted.clear();
    m_recheck.stop();

    if (!m_client->running()) {
      // the helper ended as it replied, and its end was handled by the same pass of the
      // event loop, before the roots of this mount were known: this mount is lost too
      m_lossHandled = false;
      helperLost("mo2-vfs ended as it mounted the virtual file system");
      const auto why = takeLostReason();
      throw std::runtime_error(
          why.isEmpty() ? "mo2-vfs ended as it mounted the virtual file system"
                        : why.toStdString());
    }
  }

  QJsonObject mappingRequest(const char* op) const
  {
    QJsonArray mappings;
    for (const auto& m : m_mapping) {
      QJsonObject o;
      o["source"]        = m.source;
      o["destination"]   = m.destination;
      o["is_directory"]  = m.isDirectory;
      o["create_target"] = m.createTarget;
      mappings.push_back(o);
    }

    QJsonObject r;
    r["op"]                 = op;
    r["mappings"]           = mappings;
    r["skip_file_suffixes"] = toJson(m_skipFileSuffixes);
    r["skip_directories"]   = toJson(m_skipDirectories);
    return r;
  }

  // a helper that is gone, or that stopped answering, loses the file system
  // (helperLost())
  QJsonObject send(const QJsonObject& r, std::chrono::milliseconds timeout)
  {
    try {
      return m_client->request(r, timeout);
    } catch (const std::exception& e) {
      if (!m_client->running()) {
        helperLost(QString::fromStdString(e.what()));
      }
      throw;
    }
  }

  // the helper ended, or stopped answering: one that stopped answering is killed when
  // no watched program may still use its mount, so that the refresh can't walk a hung
  // mount; then what it left mounted is unmounted (`mo2-vfs --cleanup`) before the file
  // system counts as inactive, so that the refresh doesn't walk a dead mount (ENOTCONN:
  // the data directory would look empty, and the plugin lists would be written without
  // the game's own plugins); once per helper
  void helperLost(const QString& reason)
  {
    if (m_lossHandled) {
      return;
    }
    m_lossHandled = true;

    lost(reason);

    if (m_client && !m_client->exited() && m_watched > 0) {
      // not killed: a program may still be using the mount, whose roots count as still
      // mounted (the deferred refresh must not walk a hung mount) until the mount
      // table no longer lists them (recheckLeftMounts()) or the helper recovers and
      // unmounts; the helper is killed once its mount is gone (dropLostHelper())
      log::error("mo2-vfs stopped answering while programs use the virtual file "
                 "system: {}",
                 reason);
      m_cleanupNeeded = true;

      if (m_roots.isEmpty()) {
        deactivated();
      } else {
        keepLeftMounted(m_roots, "it is still mounted on " + m_roots.join(", ") +
                                     "; the data directory is refreshed once it is "
                                     "unmounted; once the programs that use it have "
                                     "ended, unmount it with fusermount3 -uz");
      }
      return;
    }

    if (m_client && !m_client->exited()) {
      // a hung helper; its exited handler comes back here
      log::error("killing mo2-vfs, which stopped answering: {}", reason);
      killClient();
    }

    if (m_active || m_activating || !m_leftMounted.isEmpty()) {
      cleanupLeftMounts();
    }
  }

  // runs `mo2-vfs --cleanup` and checks the mount table: inactive when none of the
  // roots of the last mount is still mounted, otherwise they are left mounted
  // (isActive(), staleMounts()) and the reason says so; when the mount table can't be
  // read, all of them count as still mounted
  void cleanupLeftMounts()
  {
    cleanupStaleMounts();

    QStringList known;
    for (const auto& root : m_roots + m_leftMounted) {
      if (!known.contains(root)) {
        known.push_back(root);
      }
    }

    const auto mounted = mountedRoots();

    if (!mounted && !known.isEmpty()) {
      log::error("the mount table could not be read after the cleanup, {} counted as "
                 "still mounted",
                 known.join(", "));

      keepLeftMounted(known, "the mount table could not be read, so it may still be "
                             "mounted: " +
                                 known.join(", ") +
                                 "; the data directory is refreshed once it is "
                                 "unmounted (fusermount3 -uz)");
      m_cleanupNeeded = true;
      return;
    }

    QStringList left;
    for (const auto& root : known) {
      if (mounted && mounted->contains(root)) {
        left.push_back(root);
      }
    }

    if (left.isEmpty()) {
      // an unreadable mount table with no known root: cleaned up again next time
      m_cleanupNeeded = !mounted;
      deactivated();
      return;
    }

    log::error("the virtual file system is still mounted on {} after the cleanup",
               left.join(", "));

    keepLeftMounted(left, "it could not be unmounted: " + left.join(", ") +
                              "; the data directory is refreshed once it is "
                              "unmounted (fusermount3 -uz)");
    m_cleanupNeeded = true;
  }

  // the file system is no longer usable but is still mounted on these roots
  void keepLeftMounted(const QStringList& roots, const QString& why)
  {
    if (m_lostReason.isEmpty()) {
      m_lostReason = why;
    } else if (!m_lostReason.contains(why)) {
      m_lostReason += "; " + why;
    }
    queueLostCallback();

    m_active      = false;
    m_watched     = 0;
    m_leftMounted = roots;

    for (const auto& root : roots) {
      if (!m_stale.contains(root)) {
        m_stale.push_back(root);
      }
    }

    // checked again until the roots are gone (recheckLeftMounts())
    if (!m_recheck.isActive()) {
      m_recheck.start(vfsRecheckInterval());
    }
  }

  // while roots are left mounted (keepLeftMounted()), the mount table is checked again
  // every vfsRecheckInterval(), without blocking the event loop: `mo2-vfs --cleanup`
  // (which only unmounts the roots of helpers that are gone), then `--list-mounts`;
  // once none of the roots is listed, the file system is inactive (deactivated(), which
  // runs the deferred refresh); nothing changes when the table can't be read
  void recheckLeftMounts()
  {
    if (m_recheckProcess != nullptr || m_leftMounted.isEmpty()) {
      return;
    }

    runHelperAsync({"--cleanup"}, [this](bool, const QByteArray&) {
      runHelperAsync({"--list-mounts"}, [this](bool ok, const QByteArray& output) {
        const auto mounted = ok ? parseMountedRoots(output) : std::nullopt;
        if (!mounted || m_leftMounted.isEmpty()) {
          return;
        }

        for (const auto& root : m_leftMounted) {
          if (mounted->contains(root)) {
            return;
          }
        }

        log::info("the virtual file system is no longer mounted on {}",
                  m_leftMounted.join(", "));
        deactivated();

        // a helper killed now leaves its state file (the cleanup above ran while it was
        // alive): the next activation cleans up first
        m_cleanupNeeded = dropLostHelper();
      });
    });
  }

  // a helper that was lost (it ended, or stopped answering and still runs) is
  // discarded; one that still runs is killed first: only called once its mount is gone,
  // so that no program can be using it, and the signal goes to the helper only (its
  // programs are in process groups of their own); true when one that still ran was
  // killed
  bool dropLostHelper()
  {
    if (!m_client || m_client->running()) {
      return false;
    }

    const bool killed = !m_client->exited();

    if (killed) {
      log::debug(
          "killing mo2-vfs, which stopped answering, now that its mount is gone");

      // its end is not a loss (the exited handler would report one while activating)
      m_client->setExitedHandler(nullptr);
      killClient();
    }

    m_client.reset();
    return killed;
  }

  // waits for the recheck that runs (recheckLeftMounts()), if any: each of its
  // processes ends (killed after the deadline of 10 s) and its callbacks run, which may
  // start its next process
  void waitForRecheck()
  {
    while (m_recheckProcess != nullptr) {
      auto* process = m_recheckProcess;

      if (process->waitForFinished(10000)) {
        continue;
      }

      log::warn("a recheck of the mount table did not finish in time");
      process->kill();

      if (!process->waitForFinished(2000)) {
        // it never started, or it does not end: forgotten, without its callbacks
        process->disconnect();
        process->deleteLater();
        if (m_recheckProcess == process) {
          m_recheckProcess = nullptr;
        }
      }
    }
  }

  // runs the helper with `args` (vfsbridge::helperCommand()) without waiting for it;
  // `done` gets whether it exited with 0 and its standard output; a run that takes more
  // than 10 s is killed (done(false, ...)); `done` is not called when it can't be
  // started
  void runHelperAsync(const QStringList& args,
                      std::function<void(bool, const QByteArray&)> done)
  {
    vfsbridge::Command cmd;
    try {
      cmd = vfsbridge::helperCommand(vfsBinary(), args);
    } catch (const std::exception& e) {
      log::warn("cannot run mo2-vfs {}: {}", args.join(' '), e.what());
      return;
    }

    auto* process    = new QProcess(&m_context);
    m_recheckProcess = process;
    process->setProcessChannelMode(QProcess::SeparateChannels);

    auto* deadline = new QTimer(process);
    deadline->setSingleShot(true);
    QObject::connect(deadline, &QTimer::timeout, process, [process, args] {
      log::warn("mo2-vfs {} did not finish in time", args.join(' '));
      process->kill();
    });

    QObject::connect(process, &QProcess::errorOccurred, &m_context,
                     [this, process, args](QProcess::ProcessError error) {
                       if (error != QProcess::FailedToStart) {
                         return;
                       }
                       log::warn("cannot run mo2-vfs {}: {}", args.join(' '),
                                 process->errorString());
                       m_recheckProcess = nullptr;
                       process->deleteLater();
                     });

    QObject::connect(
        process, &QProcess::finished, &m_context,
        [this, process, done = std::move(done)](int code, QProcess::ExitStatus status) {
          m_recheckProcess = nullptr;
          process->deleteLater();
          done(status == QProcess::NormalExit && code == 0,
               process->readAllStandardOutput());
        });

    process->start(cmd.program, cmd.arguments);
    process->closeWriteChannel();
    deadline->start(10000);
  }

  // kills the helper, which stopped answering; in a container the client is only its
  // bridge to the host, and a stopped helper never sees that it is gone
  void killClient()
  {
    const auto remote = m_client->remoteHelper();
    m_client->kill();
    if (remote.pid > 0) {
      killRemoteHelper(remote);
    }
  }

  // discards the client, which waits for the helper to end, unless a program keeps it
  void resetClient()
  {
    if (m_client && keptByPrograms()) {
      m_client->leaveRunning();
    }
    m_client.reset();
  }

  void start()
  {
    const auto binary = vfsBinary();

    if (!QFileInfo(binary).isFile()) {
      throw std::runtime_error("mo2-vfs not found: " + binary.toStdString());
    }

    QStringList args;

    // no data path in the tests: the logs go to the standard error, which VfsClient
    // sends to the log of Mod Organizer
    if (const auto dp = qApp->property("dataPath"); !dp.isNull()) {
      const auto dir =
          dp.toString() + "/" + QString::fromStdWString(AppConfig::logPath());
      QDir().mkpath(dir);
      args << "--log" << dir + "/mo2-vfs.log";
    }

    args << "--log-level" << logLevelName(m_logLevel);

    const auto cmd = vfsbridge::helperCommand(binary, args);
    auto client    = std::make_unique<VfsClient>(cmd.program, cmd.arguments);

    client->setProgramExitedHandler([this](qint64 pid, int code) {
      log::debug("program {} ended with {}", pid, code);
      exitcodes::record(pid, code);
      m_programs.erase(pid);
    });

    client->setUnmountedHandler([this] {
      deactivated();
    });

    // the helper retries the unmount and reports `unmounted` when it works
    client->setUnmountFailedHandler([this](QString message, QString path) {
      if (!m_active) {
        return;
      }

      QStringList roots = m_roots;
      if (!path.isEmpty() && !roots.contains(path)) {
        roots.push_back(path);
      }

      m_cleanupNeeded = true;
      keepLeftMounted(roots, message);
    });

    client->setExitedHandler([this](QString how, QString stderrTail) {
      if (!isActive()) {
        return;
      }

      log::error("mo2-vfs ended ({}) while the virtual file system was active: {}", how,
                 stderrTail);
      helperLost(stderrTail.isEmpty() ? "mo2-vfs ended (" + how + ")"
                                      : "mo2-vfs ended (" + how + "): " + stderrTail);
    });

    m_client      = std::move(client);
    m_lossHandled = false;
  }

  // the file system stopped while it was mounted; the first reason is kept until
  // takeLostReason()
  void lost(const QString& reason)
  {
    if (m_active && m_lostReason.isEmpty()) {
      m_lostReason = reason;
      queueLostCallback();
    }
  }

  // in the thread of the connector, once the reason is complete (keepLeftMounted() may
  // add to it) and unless it was taken meanwhile
  void queueLostCallback()
  {
    QMetaObject::invokeMethod(
        &m_context,
        [this] {
          if (m_lostCallback && !m_lostReason.isEmpty()) {
            m_lostCallback();
          }
        },
        Qt::QueuedConnection);
  }

  // nothing is mounted any more
  void deactivated()
  {
    m_recheck.stop();

    if (!m_active && m_leftMounted.isEmpty()) {
      return;
    }

    m_active  = false;
    m_watched = 0;
    m_leftMounted.clear();
    m_programs.clear();

    m_pendingDeactivation = true;
    queueDeactivatedCallback();
  }

  void queueDeactivatedCallback()
  {
    if (!m_deactivated) {
      return;
    }

    // in the thread of the connector, once the event that caused this is handled
    QMetaObject::invokeMethod(
        &m_context,
        [this, f = m_deactivated, gen = m_generation] {
          // not for a deactivation that is already history, and once for those
          // queued by the same event
          if (!isActive() && gen == m_generation &&
              std::exchange(m_pendingDeactivation, false)) {
            f();
          }
        },
        Qt::QueuedConnection);
  }

  MappingType m_mapping;
  QStringList m_skipFileSuffixes;
  QStringList m_skipDirectories;
  log::Levels m_logLevel = log::Info;
  QStringList m_stale;
  QString m_lostReason;

  QObject m_context;

  // rechecks the roots left mounted (recheckLeftMounts()), and its running process
  QTimer m_recheck;
  QProcess* m_recheckProcess = nullptr;
  std::unique_ptr<VfsClient> m_client;

  // the roots of the last mount (its `ready` event)
  QStringList m_roots;

  // the roots of a file system that is not usable any more but could not be unmounted
  QStringList m_leftMounted;

  bool m_active        = false;
  bool m_mappingSent   = false;
  bool m_activating    = false;
  bool m_cleanupNeeded = false;
  bool m_lossHandled   = false;

  // activate() worked and spawn() was not called since: the next program is hooked
  bool m_mountedForSpawn = false;
  int m_watched          = 0;
  unsigned m_generation  = 0;

  // the programs started by spawn() for the current mount that have not ended
  std::set<qint64> m_programs;

  // a deactivation callback is due (delivered once, by the first queued one that runs)
  bool m_pendingDeactivation = false;
  std::function<void()> m_deactivated;
  std::function<void()> m_lostCallback;
};

std::unique_ptr<VfsConnector> createVfsConnector()
{
  auto stale = cleanupStaleMounts();

  if (!stale.isEmpty()) {
    log::warn("{} stale mounts left by a previous run", stale.size());
  }

  return std::make_unique<LinuxVfsConnector>(std::move(stale));
}
