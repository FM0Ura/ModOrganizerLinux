#include <gtest/gtest.h>

#include <QApplication>

#include <uibase/log.h>

// widgets need a QApplication; offscreen unless the caller chose a platform
int main(int argc, char** argv)
{
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
  }
  QApplication app(argc, argv);

  // TutorialControl logs (its destructor, missing widgets)
  MOBase::log::LoggerConfiguration conf;
  conf.name = "uibase-tutorial-tests";
  MOBase::log::createDefault(conf);

  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
