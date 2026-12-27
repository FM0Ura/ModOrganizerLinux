#include <gtest/gtest.h>

#include "settingsutilities.h"

#include <QSettings>
#include <QTemporaryDir>

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

// The directory refresher and the check for problems read the settings in threads of
// their own while the main thread goes through groups and arrays. QSettings is not
// thread-safe: without a lock the readers get the wrong key and corrupt the heap.
TEST(SettingsUtilities, ReadersInOtherThreadsWhileGroupsAreOpen)
{
  using namespace std::chrono_literals;

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  QSettings settings(dir.filePath("test.ini"), QSettings::IniFormat);

  set(settings, "Settings", "flag", true);
  {
    ScopedWriteArray array(settings, "customExecutables", 3);
    for (int i = 0; i < 3; ++i) {
      array.next();
      array.set("title", QString("executable %1").arg(i));
    }
  }

  std::atomic<bool> stop{false};
  std::atomic<int> wrong{0};
  std::vector<std::thread> readers;
  for (int i = 0; i < 4; ++i) {
    readers.emplace_back([&] {
      while (!stop) {
        if (!get<bool>(settings, "Settings", "flag", false)) {
          ++wrong;
        }
      }
    });
  }

  int titles     = 0;
  int rounds     = 0;
  const auto end = std::chrono::steady_clock::now() + 2s;
  while (std::chrono::steady_clock::now() < end) {
    ++rounds;
    ScopedReadArray array(settings, "customExecutables");
    array.for_each([&] {
      // nested calls in the same thread must not deadlock
      titles += array.get<QString>("title").startsWith("executable") ? 1 : 0;
    });
    ScopedGroup group(settings, "Geometry");
    group.set("round", rounds);
  }

  stop = true;
  for (auto& t : readers) {
    t.join();
  }

  EXPECT_EQ(wrong, 0);
  EXPECT_GT(rounds, 0);
  EXPECT_EQ(titles, rounds * 3);
}
