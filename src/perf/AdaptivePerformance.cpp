#include "perf/AdaptivePerformance.h"
#include <QAbstractEventDispatcher>
#include "app/Edition.h"
#include "core/Engine.h"
#include <QDateTime>
#include <QThread>
#include <windows.h>
#include <psapi.h>

namespace sb {

AdaptivePerformance* AdaptivePerformance::instance() {
    static AdaptivePerformance* a = new AdaptivePerformance;
    return a;
}

AdaptivePerformance::AdaptivePerformance() {
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) m_hw.totalRamMb = ms.ullTotalPhys / (1024 * 1024);
    m_hw.cores = QThread::idealThreadCount();
    m_eval = PerfPolicy::Evaluator(PerfPolicy::thresholdsFor(m_hw));
    connect(&m_timer, &QTimer::timeout, this, &AdaptivePerformance::sampleNow);
    // Responsiveness: the longest stretch the UI thread spent busy between two waits for events, measured from the
    // event dispatcher's own awake / aboutToBlock signals. (This used to be a 200 ms timer, which woke Atlas five times
    // a second even when nothing happened.)
    connect(EditionManager::instance(), &EditionManager::leanChanged, this, [this](bool lean) {
        m_timer.setInterval(lean ? 15000 : 10000);
    });
}

void AdaptivePerformance::start() {
    m_timer.setInterval(EditionManager::instance()->leanActive() ? 15000 : 10000);
    m_timer.start();
    m_lagClock.start();
    if (auto* d = QAbstractEventDispatcher::instance(thread()); d && !m_busyWired) {
        m_busyWired = true;
        connect(d, &QAbstractEventDispatcher::awake, this, [this] { m_busySince = m_lagClock.elapsed(); }, Qt::DirectConnection);
        connect(d, &QAbstractEventDispatcher::aboutToBlock, this, &AdaptivePerformance::probeLag, Qt::DirectConnection);
    }
}

void AdaptivePerformance::probeLag() {
    if (m_busySince < 0) return;
    const int busy = int(m_lagClock.elapsed() - m_busySince);
    m_busySince = -1;
    m_worstLag = std::max(m_worstLag, busy);
}

static quint64 fileTime100ns(const FILETIME& f) { return (quint64(f.dwHighDateTime) << 32) | f.dwLowDateTime; }

void AdaptivePerformance::sampleNow() {
    PerfPolicy::Sample s;
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) {
        s.sysTotalMb = ms.ullTotalPhys / (1024 * 1024);
        s.sysAvailMb = ms.ullAvailPhys / (1024 * 1024);
    }
    // Atlas's own process vs. the engine's processes.
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof pmc))
        s.atlasMb = pmc.PrivateUsage / (1024 * 1024);
    const auto mem = Engine::instance()->memoryBreakdown();         // one pass over the engine's processes
    s.pagesMb = mem.pagesBytes / (1024 * 1024);
    s.engineCoreMb = mem.engineBytes / (1024 * 1024);
    s.pageProcesses = mem.pageProcesses;
    s.engineMb = s.pagesMb + s.engineCoreMb;

    quint64 cpu = 0;
    for (DWORD pid : Engine::instance()->processIds()) {
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!h) continue;
        FILETIME c, e, k, u;
        if (GetProcessTimes(h, &c, &e, &k, &u)) cpu += fileTime100ns(k) + fileTime100ns(u);
        CloseHandle(h);
    }
    const qint64 wall = QDateTime::currentMSecsSinceEpoch();
    if (m_prevWallMs && wall > m_prevWallMs && cpu >= m_prevCpu100ns) {
        const double cpuMs = double(cpu - m_prevCpu100ns) / 10000.0;
        s.cpuPercent = 100.0 * cpuMs / (double(wall - m_prevWallMs) * std::max(1, m_hw.cores));
    }
    m_prevCpu100ns = cpu;
    m_prevWallMs = wall;
    s.uiLagMs = m_worstLag;
    m_worstLag = 0;
    if (tabCounter) {
        const auto [awake, open] = tabCounter();
        s.awakeTabs = awake;
        s.openTabs = open;
    }
    s.leanActive = EditionManager::instance()->leanActive();
    m_last = s;
    m_history.push_back(s);
    while (m_history.size() > 90) m_history.removeFirst();
    emit sampled(s);

    const PerfPolicy::Decision d = m_eval.feed(s);
    if (d.minor != m_applied) {
        m_applied = d.minor;
        emit minorActions(d.minor);
    }
    if (!d.recommend.isEmpty()) {
        emit recommend(d);
        m_eval.snooze();          // one notice per episode; "Later" extends the quiet period
    }
}

void AdaptivePerformance::snooze() { m_eval.snooze(); }

} // namespace sb
