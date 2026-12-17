// TutorialControl after finish(): the tutorial script (QML) can still call it between
// finish(), which drops the view, and the deferred deletion of that view (STATE.md,
// "Testes manuais de 2026-10-24", item 2: a SIGSEGV in lockUI called from the QML).
// Runs with its own main() (tutorialcontrol_main.cpp): a QApplication, offscreen.

#include <gtest/gtest.h>

#include <uibase/tutorialcontrol.h>
#include <uibase/tutorialmanager.h>

#include <QApplication>
#include <QTabWidget>
#include <QWidget>

using MOBase::TutorialControl;

namespace
{
struct TutorialControlTest : public ::testing::Test
{
  void SetUp() override
  {
    MOBase::TutorialManager::init(QCoreApplication::applicationDirPath() + "/",
                                  nullptr);
    window.resize(200, 100);
  }

  QWidget window;
};
}  // namespace

TEST_F(TutorialControlTest, LockUIAfterFinishDoesNotCrash)
{
  TutorialControl control(&window, "test");
  control.finish();
  control.lockUI(true);
  control.lockUI(false);
  SUCCEED();
}

TEST_F(TutorialControlTest, SimulateClickAfterFinishDoesNotCrash)
{
  QWidget child(&window);
  child.setGeometry(0, 0, 50, 50);

  TutorialControl control(&window, "test");
  control.finish();
  control.simulateClick(1, 1);
  QCoreApplication::processEvents();
  SUCCEED();
}

// the tab is already open: the next step would be scheduled on the view
TEST_F(TutorialControlTest, WaitForOpenTabAfterFinishDoesNotCrash)
{
  auto* tabs = new QTabWidget(&window);
  tabs->setObjectName("tabs");
  auto* page = new QWidget;
  page->setObjectName("page");
  tabs->addTab(page, "page");

  TutorialControl control(&window, "test");
  control.finish();
  EXPECT_FALSE(control.waitForTabOpen("tabs", "page"));
}
