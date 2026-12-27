// The files of the single-instance check that belong to another user
// (instancefiles_linux.h).

#include "instancefiles_linux.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QSharedMemory>
#include <QSystemSemaphore>

#include <sys/stat.h>

namespace instancefiles
{
QStringList paths(const QString& key)
{
  return {QSharedMemory::legacyNativeKey(key).nativeKey(),
          QSystemSemaphore::legacyNativeKey(key).nativeKey(),
          QDir::cleanPath(QDir::tempPath()) + "/" + key};
}

QString foreignFilesMessage(const QStringList& paths, uid_t user)
{
  QStringList files;
  for (const auto& path : paths) {
    struct stat st;
    if (::lstat(QFile::encodeName(path).constData(), &st) != 0 || st.st_uid == user) {
      continue;
    }

    // the owner may have no name, as in a container
    auto owner = QFileInfo(path).owner();
    if (owner.isEmpty()) {
      owner = QString::number(st.st_uid);
    }
    files.push_back(QObject::tr("%1 (owner: %2)").arg(path, owner));
  }

  if (files.isEmpty()) {
    return {};
  }

  return QObject::tr(
             "Mod Organizer was opened by another user, probably as root (with sudo, "
             "for example), and files of that session are in the way of this one.\n\n"
             "Close that Mod Organizer if it is still open. If these files remain, "
             "delete them as their owner or as the administrator, and open Mod "
             "Organizer again as your own user:\n\n%1")
      .arg(files.join("\n"));
}
}  // namespace instancefiles
