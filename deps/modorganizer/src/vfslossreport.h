#ifndef VFSLOSSREPORT_H
#define VFSLOSSREPORT_H

#include <QString>
#include <functional>
#include <utility>

// decides when the loss of the virtual file system (VfsConnector::takeLostReason()) is
// told, once: at the end of the run that is in progress (while it is being started or
// waited for, a dialog would be over the lock, or inside a request of the connector),
// or at once when there is none, such as after an unlock
//
class VfsLossReport
{
public:
  // `take` returns the reason, once, or an empty string; `show` tells the user
  VfsLossReport(std::function<QString()> take, std::function<void(const QString&)> show)
      : m_take(std::move(take)), m_show(std::move(show))
  {}

  VfsLossReport(const VfsLossReport&)            = delete;
  VfsLossReport& operator=(const VfsLossReport&) = delete;

  // a run in progress; they can be nested, the last one that ends tells
  class Run
  {
  public:
    explicit Run(VfsLossReport& report) : m_report(report) { ++m_report.m_runs; }

    ~Run()
    {
      if (--m_report.m_runs == 0) {
        m_report.report();
      }
    }

    Run(const Run&)            = delete;
    Run& operator=(const Run&) = delete;

  private:
    VfsLossReport& m_report;
  };

  // the file system was lost: told now, or by the run in progress
  void lost()
  {
    if (m_runs == 0) {
      report();
    }
  }

  // tells a loss that was not told yet, if any
  void report()
  {
    if (const auto reason = m_take(); !reason.isEmpty()) {
      m_show(reason);
    }
  }

private:
  std::function<QString()> m_take;
  std::function<void(const QString&)> m_show;
  int m_runs = 0;
};

#endif  // VFSLOSSREPORT_H
