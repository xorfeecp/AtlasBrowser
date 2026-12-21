#pragma once
#include <QAbstractButton>
#include "perf/PerfPolicy.h"

namespace sb {

// Toolbar memory indicator. It sizes itself from the text it actually shows (never compressed by the layout: the
// toolbar hides lower-priority items or moves them to its overflow menu instead), lines up with the 28px toolbar
// buttons, and reads the Adaptive Performance sample Atlas already takes every 10 s, so it adds no polling of its own.
//   Balanced  "812 MB"
//   Premium   "812 MB", "812 MB · 4%" or "52 + 760 MB" (Atlas + pages), chosen in Settings > Performance
//   Minimal   off by default; Settings > Performance turns it on
class ResourceIndicator : public QAbstractButton {
    Q_OBJECT
public:
    explicit ResourceIndicator(QWidget* parent = nullptr);
    void setSample(const PerfPolicy::Sample& s, bool pressure);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }
    static QString format(quint64 mb);
    static QString styleKey();            // "memory" | "cpu" | "split"
protected:
    void paintEvent(QPaintEvent*) override;
    void enterEvent(QEnterEvent*) override { m_hover = true; update(); }
    void leaveEvent(QEvent*) override { m_hover = false; update(); }
private:
    QString m_text;
    bool m_pressure = false;
    bool m_hover = false;
};

} // namespace sb
