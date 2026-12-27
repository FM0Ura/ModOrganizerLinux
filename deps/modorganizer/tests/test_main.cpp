#include <gtest/gtest.h>

#include <QCoreApplication>

#include <cstdlib>
#include <cstring>

#include <uibase/log.h>

#include "instancemanager.h"
#include "shared/fileregisterfwd.h"

// the tests link the data tree without the rest of the application; these are defined
// in files that are not part of them

// main.cpp, called by startSafeThread()
void setExceptionHandlers() {}

// directoryrefresher.cpp, same as there
MOShared::DirectoryStats::DirectoryStats()
{
  std::memset(static_cast<void*>(this), 0, sizeof(DirectoryStats));
}

// instancemanager.cpp, used by the constructor of env::Shortcut from an executable of
// the current instance, which the tests don't use
InstanceManager& InstanceManager::singleton()
{
  std::abort();
}

std::shared_ptr<Instance> InstanceManager::currentInstance() const
{
  return {};
}

// test_privatetemp.cpp: the scenarios that run in a process of their own
int privatetempChild(const char* scenario);

int main(int argc, char** argv)
{
  QCoreApplication app(argc, argv);

  // the code under test logs warnings and errors (unreadable directories, ...)
  MOBase::log::LoggerConfiguration conf;
  conf.name     = "organizer_tests";
  conf.maxLevel = MOBase::log::Debug;
  conf.pattern  = "%^[%Y-%m-%d %H:%M:%S.%e %L] %v%$";
  MOBase::log::createDefault(conf);

  if (const char* scenario = std::getenv("MO2_PRIVATETEMP_CHILD")) {
    std::exit(privatetempChild(scenario));
  }

  testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
