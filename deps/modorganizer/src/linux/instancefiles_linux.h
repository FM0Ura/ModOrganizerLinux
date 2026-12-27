#ifndef INSTANCEFILES_LINUX_H
#define INSTANCEFILES_LINUX_H

#include <QString>
#include <QStringList>

#include <sys/types.h>

// the files of the single-instance check (multiprocess.cpp) in the temporary directory,
// which every user shares. When Mod Organizer ran as root and did not exit normally, or
// is still open, the ones of root keep the other users from starting it: the shared
// memory and the semaphore, found by those files, are only accessible to their owner,
// and nobody else can replace a file in a sticky directory.
namespace instancefiles
{
// the files Qt uses for the QSharedMemory and the QLocalServer of `key`: the two of the
// shared memory (the second one is of its semaphore) and the socket; they may not exist
QStringList paths(const QString& key);

// a message for the user with the files of `paths` that exist and belong to someone
// other than `user`, and what to do about them; empty if there are none. Nothing is
// removed
QString foreignFilesMessage(const QStringList& paths, uid_t user);
}  // namespace instancefiles

#endif  // INSTANCEFILES_LINUX_H
