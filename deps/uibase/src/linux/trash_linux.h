// The user's trash on Linux (freedesktop.org Trash specification 1.0), used by
// shellDelete(..., recycle=true).

#ifndef UIBASE_LINUX_TRASH_H
#define UIBASE_LINUX_TRASH_H

#include <QString>

namespace MOBase::details
{

// moves the file or directory `path` (a symbolic link itself, not its target) to the
// home trash, $XDG_DATA_HOME/Trash, writing its .trashinfo file; name collisions in
// Trash/files get a ".N" suffix, like GLib does
//
// a file on another file system than $XDG_DATA_HOME goes to the trash of that file
// system, $topdir/.Trash-$uid (a $topdir/.Trash made by the administrator is not used);
// when it can't be created the call fails instead of deleting the file permanently, so
// the caller can decide what to do
//
// returns false and sets errno on failure
bool moveToTrash(const QString& path);

}  // namespace MOBase::details

#endif  // UIBASE_LINUX_TRASH_H
