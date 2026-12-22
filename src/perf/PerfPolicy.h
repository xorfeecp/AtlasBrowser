#pragma once
#include <QString>
#include <QStringList>
#include <QtGlobal>

namespace sb {

// Pure decision logic of the Adaptive Performance System (no Windows calls, unit tested).
// AdaptivePerformance samples the machine; this turns samples into automatic minor actions (Level 1) and into
// recommendations the user approves (Level 2). Thresholds come from the hardware, never from user-entered numbers.
namespace PerfPolicy {

struct Hardware {
    quint64 totalRamMb = 0;
    int cores = 0;
};

struct Thresholds {
    QString tier;                 // "constrained" (<= 4 GB), "standard" (<= 8 GB), "comfortable" (<= 16 GB), "ample"
    quint64 engineWarnMb = 0;     // WebView2 processes (pages, GPU, extensions) together
    quint64 atlasUiBudgetMb = 0;  // Atlas's own process (interface, caches)
    double freeRamWarn = 0;       // fraction of physical RAM still available below which memory is "tight"
    double cpuWarn = 0;           // % of all cores used by Atlas + its engine, sustained
    int lagWarnMs = 0;            // UI event-loop delay that feels sluggish
    int maxAwakeTabs = 0;         // background tabs kept alive before suggesting sleep
    int suspendMinutes = 0;       // suggested idle time before a background tab sleeps
};

Thresholds thresholdsFor(const Hardware& hw);

struct Sample {
    quint64 sysTotalMb = 0, sysAvailMb = 0;
    quint64 atlasMb = 0;          // private bytes of Atlas.exe itself
    quint64 engineMb = 0;         // private bytes of the WebView2 processes (pagesMb + engineCoreMb)
    double cpuPercent = 0;        // Atlas + engine, share of all cores, 0..100
    int uiLagMs = 0;              // worst event-loop delay in the sampling window
    int awakeTabs = 0;            // tabs with a live renderer
    int openTabs = 0;
    bool leanActive = false;
    quint64 pagesMb = 0;          // renderer processes: web pages, extension workers
    quint64 engineCoreMb = 0;     // browser process, GPU, network and other utilities
    int pageProcesses = 0;
};

enum class Minor { ReduceMotion, TrimInterfaceCaches, DeferBackgroundWork };
enum class Recommendation { EnableLean, SleepInactiveTabs, DisableHeavyFeatures };

struct Decision {
    QList<Minor> minor;                       // applied automatically
    QList<Recommendation> recommend;          // shown to the user, applied only on "Optimise now"
    QString reason;                           // short human explanation for the notification
    bool pressure = false;                    // any threshold exceeded in this sample
};

// One sample on its own (no history).
Decision evaluate(const Thresholds& t, const Sample& s);

// Sustained evaluation: a recommendation needs pressure in `needed` consecutive samples, and after the user
// says "Later" none is shown again until `cooldownSamples` samples have passed.
class Evaluator {
public:
    explicit Evaluator(const Thresholds& t, int needed = 3, int cooldownSamples = 180)
        : m_t(t), m_needed(needed), m_cooldown(cooldownSamples) {}
    Decision feed(const Sample& s);
    void snooze() { m_snoozeLeft = m_cooldown; m_streak = 0; }
    const Thresholds& thresholds() const { return m_t; }
private:
    Thresholds m_t;
    int m_needed, m_cooldown;
    int m_streak = 0;
    int m_snoozeLeft = 0;
};

QString describe(Recommendation r);
QString describe(Minor m);

} // namespace PerfPolicy
} // namespace sb
