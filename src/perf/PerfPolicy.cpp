#include "perf/PerfPolicy.h"
#include <QCoreApplication>

namespace sb::PerfPolicy {

Thresholds thresholdsFor(const Hardware& hw) {
    Thresholds t;
    const quint64 ram = hw.totalRamMb ? hw.totalRamMb : 8192;
    if (ram <= 4600) {
        t = {"constrained", 1200, 220, 0.14, 65.0, 350, 6, 10};
    } else if (ram <= 8800) {
        t = {"standard", 2200, 300, 0.11, 70.0, 280, 12, 20};
    } else if (ram <= 17000) {
        t = {"comfortable", 3600, 380, 0.08, 75.0, 250, 24, 30};
    } else {
        t = {"ample", 5200, 450, 0.06, 80.0, 250, 40, 45};
    }
    if (hw.cores > 0 && hw.cores <= 2) {           // slow CPUs feel load earlier
        t.cpuWarn -= 10;
        t.lagWarnMs += 80;
    }
    return t;
}

Decision evaluate(const Thresholds& t, const Sample& s) {
    Decision d;
    const double freeFrac = s.sysTotalMb ? double(s.sysAvailMb) / double(s.sysTotalMb) : 1.0;
    const bool memTight = freeFrac < t.freeRamWarn;
    const bool memSoon = freeFrac < t.freeRamWarn * 1.5;
    const bool engineHeavy = s.engineMb > t.engineWarnMb;
    const bool uiHeavy = s.atlasMb > t.atlasUiBudgetMb;
    const bool cpuBusy = s.cpuPercent > t.cpuWarn;
    const bool laggy = s.uiLagMs > t.lagWarnMs;
    const bool manyAwake = s.awakeTabs > t.maxAwakeTabs;

    if (laggy || memSoon) d.minor << Minor::ReduceMotion;
    if (uiHeavy || memSoon) d.minor << Minor::TrimInterfaceCaches;
    if (cpuBusy || laggy) d.minor << Minor::DeferBackgroundWork;

    d.pressure = memTight || engineHeavy || cpuBusy || laggy;
    if (!d.pressure) return d;

    if (manyAwake || engineHeavy || memTight) d.recommend << Recommendation::SleepInactiveTabs;
    if (!s.leanActive) d.recommend << Recommendation::EnableLean;
    if (cpuBusy || laggy) d.recommend << Recommendation::DisableHeavyFeatures;

    auto tr = [](const char* s) { return QCoreApplication::translate("PerfPolicy", s); };
    if (memTight) d.reason = tr("Your PC is running low on free memory.");
    else if (engineHeavy) d.reason = tr("Open pages are using more memory than usual.");
    else if (cpuBusy) d.reason = tr("Atlas is using more processor time than usual.");
    else d.reason = tr("Atlas is responding more slowly than usual.");
    return d;
}

Decision Evaluator::feed(const Sample& s) {
    Decision d = evaluate(m_t, s);
    if (m_snoozeLeft > 0) --m_snoozeLeft;
    m_streak = d.pressure ? m_streak + 1 : 0;
    if (m_streak < m_needed || m_snoozeLeft > 0) d.recommend.clear();
    return d;
}

QString describe(Recommendation r) {
    switch (r) {
    case Recommendation::EnableLean: return QCoreApplication::translate("PerfPolicy", "Turn on Lean Mode");
    case Recommendation::SleepInactiveTabs: return QCoreApplication::translate("PerfPolicy", "Put inactive tabs to sleep");
    case Recommendation::DisableHeavyFeatures: return QCoreApplication::translate("PerfPolicy", "Pause tab previews and animations");
    }
    return {};
}

QString describe(Minor m) {
    switch (m) {
    case Minor::ReduceMotion: return QStringLiteral("reduce-motion");
    case Minor::TrimInterfaceCaches: return QStringLiteral("trim-ui-caches");
    case Minor::DeferBackgroundWork: return QStringLiteral("defer-background-work");
    }
    return {};
}

} // namespace sb::PerfPolicy
