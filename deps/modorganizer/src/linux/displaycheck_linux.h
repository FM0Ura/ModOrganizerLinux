#ifndef DISPLAYCHECK_LINUX_H
#define DISPLAYCHECK_LINUX_H

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

// why Mod Organizer can't show its windows, checked before its QApplication exists
// (which aborts without a display): the Qt platforms are those of `-platform <p>` or
// `--platform <p>` in `args` (the command line, the program first), else of
// QT_QPA_PLATFORM, else the ones Qt picks from the environment. If all of them are
// "wayland" or "xcb" ones, one must have a display server that accepts a connection.
// Only a display that surely can't be reached is refused: a remote DISPLAY, for
// example, is never tried. Returns the message to show, or an empty string.
QString missingDisplayMessage(const QStringList& args, const QProcessEnvironment& env);

#endif  // DISPLAYCHECK_LINUX_H
