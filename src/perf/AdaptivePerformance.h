#pragma once
#include "perf/PerfPolicy.h"
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QTimer>
#include <functional>

namespace sb {

// The Adaptive Performance System.
//
// Every 10 s (15 s in Lean Mode) it samples the machine and Atlas, *separately*:
//   * Atlas itself: private bytes and CPU time of this process (the interface, caches, Qt);
//   * the engine: the WebView2 browser, renderer, GPU and utility processes of every open profile (pages, extensions);
//   * the system: physical memory available / total, and how late Atlas's own event loop runs (responsiveness).
// PerfPolicy turns that into Level 1 actions, applied at once (fewer animations, trimmed caches, deferred background
// work), and Level 2 recommendations that are only offered (in-browser notice, "Optimise now" / "Later").
// It never changes the edition and never acts on Level 2 without the user.
class AdaptivePerformance : public QObject {
    Q_OBJECT
public:
    static AdaptivePerformance* instance();
    void start();

    PerfPolicy::Hardware hardware() const { return m_hw; }
    const PerfPolicy::Thresholds& thresholds() const { return m_eval.thresholds(); }
    PerfPolicy::Sample last() const { return m_last; }
    QList<PerfPolicy::Sample> history() const { return m_history; }   // newest last, up to 90 samples (15 min)
    double startupMs() const { return m_startupMs; }
    void markStartupDone(double ms) { m_startupMs = ms; }

    // MainWindow tells us how many tabs exist and how many have a live renderer.
    std::function<QPair<int, int>()> tabCounter;     // (awake, open)
    void snooze();                                   // "Later"
    void sampleNow();

signals:
    void sampled(const sb::PerfPolicy::Sample& s);
    void minorActions(const QList<sb::PerfPolicy::Minor>& actions);
    void recommend(const sb::PerfPolicy::Decision& d);

private:
    AdaptivePerformance();
    void probeLag();
    QTimer m_timer;
    QElapsedTimer m_lagClock;
    qint64 m_busySince = -1;
    bool m_busyWired = false;
    int m_worstLag = 0;
    PerfPolicy::Hardware m_hw;
    PerfPolicy::Evaluator m_eval{PerfPolicy::thresholdsFor({})};
    PerfPolicy::Sample m_last;
    QList<PerfPolicy::Sample> m_history;
    quint64 m_prevCpu100ns = 0;
    qint64 m_prevWallMs = 0;
    QList<PerfPolicy::Minor> m_applied;
    double m_startupMs = 0;
};

} // namespace sb
