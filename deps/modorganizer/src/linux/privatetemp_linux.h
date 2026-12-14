#ifndef PRIVATETEMP_LINUX_H
#define PRIVATETEMP_LINUX_H

#include <QString>
#include <QtGlobal>

// a private temporary directory on Linux for the extraction of archives (spec of the
// v2.5.2.5 fixes, section 5.2, approach B): /tmp is shared by every user, and the files
// that InstallationManager extracts for the installers (and installer_fomod reads back)
// had predictable names there. The directory is mo2-XXXXXX of mode 0700 in TMPDIR (or
// /tmp); TMPDIR itself is not changed, so QDir::tempPath(), Python plugins and every
// program started by Mod Organizer keep the usual temporary directory.
namespace privatetemp
{
// creates `base`/mo2-XXXXXX (mkdtemp, mode 0700) with an owner.pid file holding `pid`;
// returns its path, or empty on a failure (logged)
QString setUp(const QString& base, qint64 pid);

// removes the mo2-* directories of `base` that belong to this user and whose owner.pid
// names a process that no longer exists; directories without owner.pid, of another
// user, with a living owner and symbolic links are kept
void cleanStale(const QString& base);

// once per process (later calls, as in a restart in the same process, do nothing):
// cleans the stale directories of TMPDIR (or /tmp), sets up the private directory and
// removes it at a normal exit (only in this process, not in a forked child); TMPDIR is
// left as it is
void install();

// removes the private directory now, as the normal exit would (only in the process
// that installed it); path() falls back to QDir::tempPath() afterwards. For an exit
// that skips the atexit handlers, like the execv() of a self-update
void remove();

// the private directory, or QDir::tempPath() (with a warning, logged once) when
// install() did not run or failed
QString path();
}  // namespace privatetemp

#endif  // PRIVATETEMP_LINUX_H
