#ifndef NXMHANDLER_LINUX_H
#define NXMHANDLER_LINUX_H

#include "vfsbridge_linux.h"

#include <QString>
#include <QStringList>

#include <functional>

// Mod Organizer as the handler of nxm:// links on Linux: a desktop file that runs it
// with the link, made the default handler of x-scheme-handler/nxm with xdg-mime, run on
// the host through vfsbridge when Mod Organizer runs in a container (spec of Phase 4a,
// section 4). Replaces nxmhandler.exe of Windows.
namespace nxmhandler
{
// the name of the desktop file, which is also how xdg-mime names the handler; not
// modorganizer2-nxm-handler.desktop, the file the Wine installer of Mod Organizer 2
// writes
inline constexpr char DesktopFileName[] = "org.modorganizer.ModOrganizer2.nxm.desktop";
inline constexpr char MimeType[]        = "x-scheme-handler/nxm";

// modl:// links (../modllink.h): a desktop file of their own, only written when the
// user asks for it with the button of the settings (registerModlHandler())
inline constexpr char ModlDesktopFileName[] =
    "org.modorganizer.ModOrganizer2.modl.desktop";
inline constexpr char ModlMimeType[] = "x-scheme-handler/modl";

// .mo2list files (modlists): a second desktop file with the MIME type
// application/x-mo2list (Exec ends with %f) and the shared-mime-info package that
// maps *.mo2list to it, registered together with the nxm handler by registerHandler()
inline constexpr char Mo2listDesktopFileName[] =
    "org.modorganizer.ModOrganizer2.mo2list.desktop";
inline constexpr char Mo2listMimeType[]     = "application/x-mo2list";
inline constexpr char Mo2listMimeFileName[] = "org.modorganizer.mo2list.xml";

// the key of both desktop files with the version of Mod Organizer that wrote them:
// without force, a desktop file of a newer or the same version whose program still
// exists is kept (shouldRewrite()), so that an AppImage started from another folder
// does not take the handler over
inline constexpr char VersionKey[] = "X-ModOrganizer-Version";

// what decides how the desktop file starts Mod Organizer
struct Environment
{
  // $APPIMAGE (Phase 5)
  QString appImage;
  // $CONTAINER_ID, set by distrobox
  QString containerId;
  // vfsbridge::mode() is Host
  bool inContainer = false;
  // QCoreApplication::applicationFilePath()
  QString executable;
  // createVersionInfo().string(), written as VersionKey
  QString version;
};

Environment currentEnvironment();

// one argument of an Exec line, quoted by the rules of the Desktop Entry Specification
// (in double quotes when it has a reserved character, with ", `, $ and \ escaped; %
// doubled); the string escapes of the file are applied by desktopFileContent()
QString quoteExecArgument(const QString& arg);

// the program and arguments that start Mod Organizer, without the link: the AppImage,
// `distrobox enter <container> -- <executable>` in a container, or the executable;
// throws std::runtime_error in a container that is not a distrobox (no CONTAINER_ID)
QStringList launcher(const Environment& env);

// the whole desktop file; throws like launcher()
QString desktopFileContent(const Environment& env);

// the desktop file of modl links; throws like launcher()
QString modlDesktopFileContent(const Environment& env);

// the desktop file of .mo2list files; throws like launcher()
QString mo2listDesktopFileContent(const Environment& env);

// the value of VersionKey in the [Desktop Entry] group of `content`, or empty
QString desktopFileVersion(const QString& content);

// the first argument of the Exec line in the [Desktop Entry] group of `content` (the
// AppImage, distrobox or the executable), with the string escapes and the quoting
// rules undone, or empty
QString desktopFileProgram(const QString& content);

// all the arguments of that Exec line, unquoted like desktopFileProgram()
QStringList desktopFileArguments(const QString& content);

// the program whose absence makes the desktop file stale: the executable after `--`
// of a distrobox Exec line (distrobox itself is on the host, not in the container),
// otherwise desktopFileProgram(); empty when there is none
QString desktopFileTarget(const QString& content);

// whether a desktop file of ours with `content` must be written again by
// `runningVersion` without force: when it is empty, when its program does not exist,
// when its version is missing or cannot be parsed or when it is older than
// `runningVersion`; never throws
bool shouldRewrite(const QString& content, bool programExists,
                   const QString& runningVersion);

// whether the program of an Exec line exists: an absolute path is a file, a name is
// looked up in the PATH; empty is false
bool programExists(const QString& program);

// the shared-mime-info package of .mo2list files
QString mo2listMimeXml();

enum class Action
{
  None,
  WriteFile,
  WriteFileAndSetDefault
};

// what to do given the current default handler (the output of `xdg-mime query
// default`, trimmed here): table of section 4.2 of the spec
Action decide(const QString& currentDefault, bool force);

// $XDG_DATA_HOME/applications and the desktop file in it
QString applicationsDir();
QString desktopFilePath();
QString modlDesktopFilePath();

// `xdg-mime query default x-scheme-handler/nxm`, `xdg-mime default <file>
// x-scheme-handler/nxm` and `update-desktop-database <dir>`, through
// vfsbridge::helperCommand() (on the host in a container; throws like it)
vfsbridge::Command queryCommand();
vfsbridge::Command setDefaultCommand();
vfsbridge::Command updateDatabaseCommand(const QString& dir);

// the same for x-scheme-handler/modl
vfsbridge::Command modlQueryCommand();
vfsbridge::Command modlSetDefaultCommand();

// $XDG_DATA_HOME/mime, the package in its packages/ and the desktop file of .mo2list
QString mimeDir();
QString mo2listMimePackagePath();
QString mo2listDesktopFilePath();

// `xdg-mime query default application/x-mo2list`, `xdg-mime default <file>
// application/x-mo2list` and `update-mime-database <dir>`, through
// vfsbridge::helperCommand()
vfsbridge::Command mo2listQueryCommand();
vfsbridge::Command mo2listSetDefaultCommand();
vfsbridge::Command updateMimeDatabaseCommand(const QString& dir);

// ok is false only on an error, with its cause in message; nothing changed (the
// handler of another program, without force) is a success
using Done = std::function<void(bool ok, const QString& message)>;

// registers Mod Organizer for nxm:// links (decide(), then the desktop file, `xdg-mime
// default` and `update-desktop-database`, whose failure is only logged), then the same
// for .mo2list files, where nothing is an error, only a logged warning (a missing
// update-mime-database keeps the menu entry working). The desktop file of modl links is
// only brought up to date, when there is one. Asynchronous:
// `done` is always called later from the event loop of the application, never from
// inside this call.
void registerHandler(bool force, Done done);

// registers Mod Organizer for modl:// links, whatever the current handler is; `done` is
// called like the one of registerHandler()
void registerModlHandler(Done done);

// logs the current handler and the Exec line of our desktop file (debug), for
// NexusSettings::dump(); waits up to 5 seconds for xdg-mime
void dump();
}  // namespace nxmhandler

#endif  // NXMHANDLER_LINUX_H
