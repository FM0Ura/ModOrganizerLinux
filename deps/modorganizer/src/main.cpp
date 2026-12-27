#include "commandline.h"
#include "env.h"
#include "instancemanager.h"
#include "loglist.h"
#include "moapplication.h"
#include "multiprocess.h"
#include "organizercore.h"
#include "shared/util.h"
#include "thread_utils.h"
#include <log.h>
#include <report.h>

#ifndef _WIN32
#include "linux/appimage_linux.h"
#include "linux/displaycheck_linux.h"
#include "linux/privatetemp_linux.h"
#include "linux/selfupdate_linux.h"
#include <QProcessEnvironment>
#include <optional>
#endif

using namespace MOBase;

#ifdef _WIN32
thread_local LPTOP_LEVEL_EXCEPTION_FILTER g_prevExceptionFilter = nullptr;
thread_local std::terminate_handler g_prevTerminateHandler      = nullptr;
#endif

int run(int argc, char* argv[]);

int main(int argc, char* argv[])
{
  const int r = run(argc, argv);
  std::cout << "mod organizer done\n";

#ifndef _WIN32
  // an installed update of the AppImage: its new version replaces this process, now
  // that the application is gone (virtual file system unmounted, single-instance lock
  // released); only returns if that fails
  std::cout.flush();
  // execv() does not run the atexit handlers: the private directory goes first (the
  // process exits anyway if execv() fails)
  privatetemp::remove();
  selfupdate::runPendingReexec();
#endif

  return r;
}

int run(int argc, char* argv[])
{
  MOShared::SetThisThreadName("main");
  setExceptionHandlers();

#ifndef _WIN32
  // inside an AppImage: back to the environment of the host, for the whole process
  appimage::captureAndRestore();
#endif

  cl::CommandLine cl;
  if (auto r = cl.process(GetCommandLineW())) {
    return *r;
  }

  initLogging();

#ifndef _WIN32
  // without a display, QApplication aborts, which looks like a crash
  {
    QStringList args;
    for (int i = 0; i < argc; ++i) {
      args.push_back(QString::fromLocal8Bit(argv[i]));
    }

    const auto why =
        missingDisplayMessage(args, QProcessEnvironment::systemEnvironment());
    if (!why.isEmpty()) {
      log::error("{}", why);
      return 1;
    }
  }
#endif

  // must be after logging
  TimeThis tt("main() multiprocess");

#ifndef _WIN32
  // restarting in the same process crashed in OzoneUtilQt::getQOpenGLContext at the
  // second aboutToQuit of QtWebEngine (STATE.md, manual tests of 2026-10-24, item 1)
  QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

  // QtWebEngine (the Nexus page panel, the Nexus tab of the mod information) rendered
  // black pages from the AppImage: Chromium found no GBM and fell back to a Vulkan
  // path that did not work (manual tests of 2026-10-27); software rendering is enough
  // for these pages, unless the user chose other flags
  if (qEnvironmentVariableIsEmpty("QTWEBENGINE_CHROMIUM_FLAGS")) {
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--disable-gpu");
  }
#endif

  MOApplication app(argc, argv);

  // check if the command line wants to run something right now
  if (auto r = cl.runPostApplication(app)) {
    return *r;
  }

  // check if there's another process running
#ifdef _WIN32
  MOMultiProcess multiProcess(cl.multiple());
#else
  // it throws when the shared memory can't be used, for example if it is of root
  std::optional<MOMultiProcess> multiProcessStorage;
  try {
    multiProcessStorage.emplace(cl.multiple());
  } catch (const std::exception& e) {
    reportError(e.what());
    return 1;
  }
  MOMultiProcess& multiProcess = *multiProcessStorage;
#endif

  if (multiProcess.ephemeral()) {
    // this is not the primary process

    if (cl.forwardToPrimary(multiProcess)) {
      // but there's something on the command line that could be forwarded to
      // it, so just exit
      return 0;
    }

    QMessageBox::information(
        nullptr, QObject::tr("Mod Organizer"),
        QObject::tr("An instance of Mod Organizer is already running"));

    return 1;
  }

#ifndef _WIN32
  // the private directory where the archives are extracted for the installers; only
  // the primary process installs mods, a second one (an nxm link) only forwards
  privatetemp::install();
#endif

  // check if the command line wants to run something right now
  if (auto r = cl.runPostMultiProcess(multiProcess)) {
    return *r;
  }

  tt.stop();

  // stuff that's done only once, even if MO restarts in the loop below
  app.firstTimeSetup(multiProcess);

  // force the "Select instance" dialog on startup, only for first loop or when
  // the current instance cannot be used
  bool pick = cl.pick();

  // MO runs in a loop because it can be restarted in several ways, such as
  // when switching instances or changing some settings
  for (;;) {
    try {
      auto& m = InstanceManager::singleton();

      if (cl.instance()) {
        m.overrideInstance(*cl.instance());
      }

      if (cl.profile()) {
        m.overrideProfile(*cl.profile());
      }

      // set up plugins, OrganizerCore, etc.
      {
        const auto r = app.setup(multiProcess, pick);
        pick         = false;

        if (r == RestartExitCode || r == ReselectExitCode) {
          // resets things when MO is "restarted"
          app.resetForRestart();

          // don't reprocess command line
          cl.clear();

          if (r == ReselectExitCode) {
            pick = true;
          }

          continue;
        } else if (r != 0) {
          // something failed, quit
          return r;
        }
      }

      // check if the command line wants to run something right now
      if (auto r = cl.runPostOrganizer(app.core())) {
        return *r;
      }

      // a .mo2list given on the command line is imported once the main window is up
      // (cl.clear() on a restart drops it, and run() uses it only once)
      if (const auto list = cl.mo2listPath()) {
        app.setStartupMo2list(*list);
      }

      // run the main window
      const auto r = app.run(multiProcess);

      if (r == RestartExitCode) {
        // resets things when MO is "restarted"
        app.resetForRestart();

        // don't reprocess command line
        cl.clear();

        continue;
      }

      return r;
    } catch (const std::exception& e) {
      reportError(e.what());
      return 1;
    }
  }
}

#ifdef _WIN32
LONG WINAPI onUnhandledException(_EXCEPTION_POINTERS* ptrs)
{
  const auto path = OrganizerCore::getGlobalCoreDumpPath();
  const auto type = OrganizerCore::getGlobalCoreDumpType();

  const auto r = env::coredump(path.empty() ? nullptr : path.c_str(), type);

  if (r) {
    log::error("ModOrganizer has crashed, core dump created.");
  } else {
    log::error("ModOrganizer has crashed, core dump failed");
  }

  // g_prevExceptionFilter somehow sometimes point to this function, making this
  // recurse and create hundreds of core dump, not sure why
  if (g_prevExceptionFilter && ptrs && g_prevExceptionFilter != onUnhandledException)
    return g_prevExceptionFilter(ptrs);
  else
    return EXCEPTION_CONTINUE_SEARCH;
}

void onTerminate() noexcept
{
  __try {
    // force an exception to get a valid stack trace for this thread
    *(int*)0 = 42;
  } __except (onUnhandledException(GetExceptionInformation()),
              EXCEPTION_EXECUTE_HANDLER) {
  }

  if (g_prevTerminateHandler) {
    g_prevTerminateHandler();
  } else {
    std::abort();
  }
}

void setExceptionHandlers()
{
  if (g_prevExceptionFilter) {
    // already called
    return;
  }

  g_prevExceptionFilter  = SetUnhandledExceptionFilter(onUnhandledException);
  g_prevTerminateHandler = std::set_terminate(onTerminate);
}
#endif  // _WIN32, setExceptionHandlers() is in src/linux/main_linux.cpp on Linux
