#pragma once
#include "perf/PerfPolicy.h"
#include "ui/redesign/ToolbarPill.h"
#include <QPointer>
#include <functional>

namespace sb {

class ResourcePopover;

// Toolbar memory indicator ("RAM 842 MB"). It sizes itself from the text it shows (never compressed: the toolbar
// moves lower-priority items to the ⋮ menu instead), and reads the Adaptive Performance sample Atlas already takes
// every 10 s, so it adds no polling of its own. A click opens the details: how much of the PC's memory Atlas uses,
// split into Atlas itself, web pages and extensions, and the browser engine.
//   Minimal   off by default (Settings > Toolbar turns it on)
//   Balanced  "RAM 842 MB"
//   Premium   "RAM 842 MB", "RAM 842 MB · 4%" or "RAM 52 + 790 MB" (Settings > Toolbar)
class ResourceIndicator : public ToolbarPill {
    Q_OBJECT
public:
    explicit ResourceIndicator(QWidget* parent = nullptr);
    void setSample(const PerfPolicy::Sample& s, bool pressure);
    static QString format(quint64 mb);
    static QString styleKey();            // "memory" | "cpu" | "split"
    QString summary() const;              // "RAM 842 MB (10%)" for the ⋮ menu
    void openDetails(QWidget* anchor);
    std::function<void()> openMore;      // Premium: Diagnostics, else Settings > Performance
    std::function<QRect()> windowRect;
private:
    PerfPolicy::Sample m_sample;
    bool m_pressure = false;
    QPointer<ResourcePopover> m_pop;
};

} // namespace sb
