// Linux implementation of reportError(): the Windows version falls back to a native
// MessageBoxW when no Qt window exists.

#include "log.h"
#include "report.h"

#include <QApplication>
#include <QMainWindow>
#include <QMessageBox>

#include <cstdio>

namespace MOBase
{

// defined in report.cpp
QWidget* topLevelWindow();

void reportError(const QString& message)
{
  log::error("{}", message);

  // no widgets without a QApplication (command line tools, tests), and nobody to close
  // a dialog without a screen, where `ModOrganizer run` would wait for ever: stderr
  // only
  if (!qobject_cast<QApplication*>(QCoreApplication::instance()) ||
      QGuiApplication::platformName() == "offscreen" ||
      QGuiApplication::platformName() == "minimal") {
    std::fprintf(stderr, "%s\n", message.toLocal8Bit().constData());
    return;
  }

  if (auto* mw = topLevelWindow()) {
    QMessageBox::warning(mw, QObject::tr("Error"), message, QMessageBox::Ok);
  } else {
    criticalOnTop(message);
  }
}

}  // namespace MOBase
