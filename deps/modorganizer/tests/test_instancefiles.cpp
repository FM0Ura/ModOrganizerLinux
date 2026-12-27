// the message about the files of the single-instance check left by another user, such
// as root

#include <gtest/gtest.h>

#include <QFile>
#include <QFileInfo>
#include <QLocalServer>
#include <QSharedMemory>
#include <QTemporaryDir>

#include <unistd.h>

#include "linux/instancefiles_linux.h"

namespace
{
void touch(const QString& path)
{
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly)) << path.toStdString();
}
}  // namespace

TEST(InstanceFiles, PathsAreTheOnesQtUses)
{
  // a key of this test only, never the one of Mod Organizer
  const auto key = QString("mo2-test-%1").arg(::getpid());

  const auto paths = instancefiles::paths(key);
  ASSERT_EQ(3, paths.size());

  {
    QSharedMemory memory;
    memory.setKey(key);
    ASSERT_TRUE(memory.create(1)) << memory.errorString().toStdString();

    QLocalServer server;
    server.setSocketOptions(QLocalServer::WorldAccessOption);
    ASSERT_TRUE(server.listen(key)) << server.errorString().toStdString();

    EXPECT_EQ(memory.nativeKey().toStdString(), paths[0].toStdString());
    EXPECT_EQ(server.fullServerName().toStdString(), paths[2].toStdString());

    for (const auto& path : paths) {
      EXPECT_TRUE(QFileInfo::exists(path)) << path.toStdString();
    }
  }

  // a normal exit leaves nothing behind
  for (const auto& path : paths) {
    EXPECT_FALSE(QFileInfo::exists(path)) << path.toStdString();
  }
}

TEST(InstanceFiles, FilesOfAnotherUserAreListed)
{
  QTemporaryDir dir;
  const auto memory = dir.filePath("memory");
  const auto socket = dir.filePath("socket");
  const auto gone   = dir.filePath("gone");
  touch(memory);
  touch(socket);

  // the files belong to this user, so the message is asked for as another one
  const auto message =
      instancefiles::foreignFilesMessage({memory, gone, socket}, ::geteuid() + 1);
  const auto owner = QFileInfo(memory).owner();

  EXPECT_TRUE(message.contains(memory + " (owner: " + owner + ")"))
      << message.toStdString();
  EXPECT_TRUE(message.contains(socket)) << message.toStdString();
  EXPECT_FALSE(message.contains(gone)) << message.toStdString();
  EXPECT_TRUE(message.contains("root")) << message.toStdString();

  // only reported, never removed
  EXPECT_TRUE(QFileInfo::exists(memory));
  EXPECT_TRUE(QFileInfo::exists(socket));
}

TEST(InstanceFiles, FilesOfThisUserAreNotReported)
{
  QTemporaryDir dir;
  touch(dir.filePath("memory"));

  EXPECT_EQ("", instancefiles::foreignFilesMessage(
                    {dir.filePath("memory"), dir.filePath("gone")}, ::geteuid())
                    .toStdString());
}
