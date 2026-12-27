#include <gtest/gtest.h>

#include <QString>
#include <QStringList>
#include <utility>

#include "vfslossreport.h"

namespace
{
struct VfsLossReportTest : public ::testing::Test
{
  QString pending;
  QStringList shown;
  VfsLossReport report{[this] {
                         return std::exchange(pending, {});
                       },
                       [this](const QString& reason) {
                         shown.push_back(reason);
                       }};

  void lose(const QString& reason)
  {
    pending = reason;
    report.lost();
  }
};
}  // namespace

// after an unlock, or a run that is not waited for
TEST_F(VfsLossReportTest, ToldAtOnceWithoutARun)
{
  lose("a");
  EXPECT_EQ(shown, QStringList{"a"});
  report.lost();
  report.report();
  EXPECT_EQ(shown, QStringList{"a"});
}

// a run without the refresh flag: afterRun() is not called
TEST_F(VfsLossReportTest, ToldWhenTheRunEnds)
{
  {
    const VfsLossReport::Run run(report);
    lose("a");
    EXPECT_TRUE(shown.isEmpty());
  }
  EXPECT_EQ(shown, QStringList{"a"});
}

TEST_F(VfsLossReportTest, NestedRunsTellOnceAtTheEndOfTheLast)
{
  {
    const VfsLossReport::Run run(report);
    {
      const VfsLossReport::Run wait(report);
      lose("a");
    }
    EXPECT_TRUE(shown.isEmpty());
  }
  EXPECT_EQ(shown, QStringList{"a"});
}

// afterRun() tells it before the refresh, inside the run
TEST_F(VfsLossReportTest, NotToldAgainWhenTheRunEnds)
{
  {
    const VfsLossReport::Run run(report);
    lose("a");
    report.report();
    EXPECT_EQ(shown, QStringList{"a"});
  }
  EXPECT_EQ(shown, QStringList{"a"});
}

TEST_F(VfsLossReportTest, NothingToTell)
{
  {
    const VfsLossReport::Run run(report);
  }
  report.lost();
  EXPECT_TRUE(shown.isEmpty());
}
