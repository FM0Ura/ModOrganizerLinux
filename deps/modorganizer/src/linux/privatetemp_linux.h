#ifndef PRIVATETEMP_LINUX_H
#define PRIVATETEMP_LINUX_H

#include <QProcessEnvironment>
#include <QString>
#include <QtGlobal>

#include <optional>

// a private temporary directory for the whole process on Linux (spec of the v2.5.2.5
// fixes, section 5.2): /tmp is shared by every user and the extraction of archives
// (InstallationManager, installer_fomod, LOOT, Python plugins through tempfile) writes
// predictable names in QDir::tempPath(); TMPDIR points to a directory of mode 0700
// instead, so that all of them use it without changing any plugin. Programs started
// with Run get the original TMPDIR back (restoreOriginal()).
namespace privatetemp
{
// creates `base`/mo2-XXXXXX (mkdtemp, mode 0700) with an owner.pid file holding `pid`;
// returns its path, or empty on a failure (logged)
QString setUp(const QString& base, qint64 pid);

// removes the mo2-* directories of `base` that belong to this user and whose owner.pid
// names a process that no longer exists; directories without owner.pid, of another
// user, with a living owner and symbolic links are kept
void cleanStale(const QString& base);

// once per process (later calls do nothing): remembers the original TMPDIR, cleans the
// stale directories of its base (the original TMPDIR, or /tmp), sets up the private
// directory, points TMPDIR to it and removes it at a normal exit; on a failure TMPDIR
// is left as it was. Must run after the single-instance check (MOMultiProcess), whose
// lock and socket live in the shared temporary directory.
void install();

// puts the original TMPDIR back in `env` (or removes it if it was not set); does
// nothing when install() did not change TMPDIR
void restoreOriginal(QProcessEnvironment& env);

// for the tests: an original TMPDIR as if install() had run (nullopt: it was not set),
// and back to the state before install()
void setOriginalForTesting(std::optional<QString> original);
void resetForTesting();
}  // namespace privatetemp

#endif  // PRIVATETEMP_LINUX_H
