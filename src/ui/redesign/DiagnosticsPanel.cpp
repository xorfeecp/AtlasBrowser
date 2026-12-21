#include "ui/redesign/DiagnosticsPanel.h"
#include "app/Diagnostics.h"
#include "app/Edition.h"
#include "perf/AdaptivePerformance.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include "ui/design/Components.h"
#include <QDateTime>
#include <QFile>
#include <QFileDialog>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStandardPaths>
#include <QToolButton>
#include <QVBoxLayout>

namespace sb {

namespace {
// One metric over the sampling history, drawn as an area chart with its latest value and the warning line.
class Spark : public QWidget {
public:
    Spark(const QString& title, const QString& unit, std::function<double(const PerfPolicy::Sample&)> value, double warn, QWidget* parent)
        : QWidget(parent), m_title(title), m_unit(unit), m_value(std::move(value)), m_warn(warn) { setMinimumSize(300, 120); }
protected:
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        const auto& pal = th->palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
        p.setPen(QPen(pal.hairline, 1));
        p.setBrush(pal.card);
        p.drawRoundedRect(r, th->metrics().radiusLg, th->metrics().radiusLg);
        const auto hist = AdaptivePerformance::instance()->history();
        p.setFont(th->uiFont(12, QFont::Medium));
        p.setPen(pal.text2);
        p.drawText(r.adjusted(14, 10, -14, 0), Qt::AlignLeft | Qt::AlignTop, m_title);
        const double last = hist.isEmpty() ? 0 : m_value(hist.last());
        p.setFont(th->uiFont(20, QFont::DemiBold));
        p.setPen(m_warn > 0 && last >= m_warn ? pal.warning : pal.text);
        p.drawText(r.adjusted(14, 28, -14, 0), Qt::AlignLeft | Qt::AlignTop, QString::number(last, 'f', 0) + " " + m_unit);
        const QRectF plot = r.adjusted(14, 62, -14, -12);
        if (hist.size() < 2) {
            p.setFont(th->uiFont(11));
            p.setPen(pal.muted);
            p.drawText(plot, Qt::AlignCenter, QObject::tr("Collecting samples (every 10 s)…"));
            return;
        }
        double maxV = m_warn > 0 ? m_warn * 1.15 : 1;
        for (const auto& s : hist) maxV = std::max(maxV, m_value(s) * 1.1);
        const int n = int(hist.size());
        QPainterPath line, area;
        for (int i = 0; i < n; ++i) {
            const QPointF pt(plot.left() + plot.width() * i / (n - 1), plot.bottom() - plot.height() * m_value(hist[i]) / maxV);
            if (i == 0) { line.moveTo(pt); area.moveTo(plot.left(), plot.bottom()); area.lineTo(pt); }
            else { line.lineTo(pt); area.lineTo(pt); }
        }
        area.lineTo(plot.right(), plot.bottom());
        area.closeSubpath();
        QColor fill = pal.accent;
        fill.setAlpha(36);
        p.fillPath(area, fill);
        p.setPen(QPen(pal.accent, 1.8));
        p.setBrush(Qt::NoBrush);
        p.drawPath(line);
        if (m_warn > 0 && m_warn < maxV) {
            const qreal y = plot.bottom() - plot.height() * m_warn / maxV;
            p.setPen(QPen(pal.warning, 1, Qt::DashLine));
            p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        }
    }
private:
    QString m_title, m_unit;
    std::function<double(const PerfPolicy::Sample&)> m_value;
    double m_warn;
};
} // namespace

DiagnosticsPanel::DiagnosticsPanel(QWidget* parent)
    : QDialog(parent, Qt::Window | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Diagnostics"));
    auto* th = Theme::instance();
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(20, 20, 20, 28);
    auto* card = new QWidget(this);
    outer->addWidget(card);
    FloatCard::paintCardBehind(this, card, th->metrics().radiusXl);
    auto* l = new QVBoxLayout(card);
    l->setContentsMargins(24, 14, 14, 20);
    l->setSpacing(12);
    auto* top = new QHBoxLayout;
    auto* icon = new QLabel(card);
    icon->setPixmap(ui::glyphBadge(Theme::Activity, 34, th->accent()));
    top->addWidget(icon);
    auto* titles = new QVBoxLayout;
    titles->setSpacing(0);
    titles->addWidget(ui::heading(tr("Diagnostics"), 3, card));
    titles->addWidget(ui::caption(tr("Live from this PC. Nothing here leaves Atlas unless you export it."), card));
    top->addLayout(titles, 1);
    auto* close = new QToolButton(card);
    close->setObjectName("Chrome");
    close->setIcon(th->glyph(Theme::Close, 14, th->text2()));
    close->setFixedSize(30, 30);
    connect(close, &QToolButton::clicked, this, &QDialog::close);
    top->addWidget(close, 0, Qt::AlignTop);
    l->addLayout(top);

    m_summary = ui::body(QString(), card);
    l->addWidget(m_summary);
    const auto& t = AdaptivePerformance::instance()->thresholds();
    m_charts = new QWidget(card);
    auto* g = new QGridLayout(m_charts);
    g->setContentsMargins(0, 0, 0, 0);
    g->setSpacing(10);
    g->addWidget(new Spark(tr("Atlas interface memory"), "MB", [](const PerfPolicy::Sample& s) { return double(s.atlasMb); }, double(t.atlasUiBudgetMb), m_charts), 0, 0);
    g->addWidget(new Spark(tr("Web pages and engine memory"), "MB", [](const PerfPolicy::Sample& s) { return double(s.engineMb); }, double(t.engineWarnMb), m_charts), 0, 1);
    g->addWidget(new Spark(tr("Processor (Atlas + pages)"), "%", [](const PerfPolicy::Sample& s) { return s.cpuPercent; }, t.cpuWarn, m_charts), 1, 0);
    g->addWidget(new Spark(tr("Interface delay"), "ms", [](const PerfPolicy::Sample& s) { return double(s.uiLagMs); }, double(t.lagWarnMs), m_charts), 1, 1);
    l->addWidget(m_charts, 1);
    m_limits = ui::caption(QString(), card);
    m_limits->setWordWrap(true);
    l->addWidget(m_limits);
    auto* foot = new QHBoxLayout;
    foot->addStretch(1);
    auto* exp = ui::secondary(tr("Export JSON"), card);
    connect(exp, &QPushButton::clicked, this, &DiagnosticsPanel::exportJson);
    foot->addWidget(exp);
    auto* free = ui::primary(tr("Free memory now"), card);
    connect(free, &QPushButton::clicked, this, [this] { if (freeMemory) freeMemory(); AdaptivePerformance::instance()->sampleNow(); });
    foot->addWidget(free);
    l->addLayout(foot);
    connect(AdaptivePerformance::instance(), &AdaptivePerformance::sampled, this, [this] { refresh(); });
    resize(820, 620);
    refresh();
}

void DiagnosticsPanel::refresh() {
    auto* ap = AdaptivePerformance::instance();
    const auto s = ap->last();
    const auto hw = ap->hardware();
    const auto& t = ap->thresholds();
    m_summary->setText(tr("%1 · %2 GB memory (%3 GB free) · %4 threads · %5 of %6 tabs awake · %7 · started in %8 ms")
                           .arg(EditionPolicy::displayName(EditionManager::instance()->edition()))
                           .arg(QString::number(hw.totalRamMb / 1024.0, 'f', 1)).arg(QString::number(s.sysAvailMb / 1024.0, 'f', 1))
                           .arg(hw.cores).arg(s.awakeTabs).arg(s.openTabs)
                           .arg(s.leanActive ? tr("Lean Mode on") : tr("Lean Mode off"))
                           .arg(QString::number(ap->startupMs(), 'f', 0)));
    m_limits->setText(tr("Limits for a \u201C%1\u201D PC: engine %2 MB, interface %3 MB, free memory under %4%, CPU %5% sustained, "
                         "interface delay %6 ms. Dashed lines mark them; Atlas suggests changes only after 30 s above a limit.")
                          .arg(t.tier).arg(t.engineWarnMb).arg(t.atlasUiBudgetMb).arg(int(t.freeRamWarn * 100)).arg(int(t.cpuWarn)).arg(t.lagWarnMs));
    for (auto* w : m_charts->findChildren<QWidget*>()) w->update();
}

void DiagnosticsPanel::exportJson() {
    const QString f = QFileDialog::getSaveFileName(this, tr("Export diagnostics"),
                                                   QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/atlas-diagnostics.json",
                                                   tr("JSON (*.json)"));
    if (f.isEmpty()) return;
    QJsonArray samples;
    for (const auto& s : AdaptivePerformance::instance()->history())
        samples.append(QJsonObject{{"atlasMb", qint64(s.atlasMb)}, {"engineMb", qint64(s.engineMb)}, {"cpu", s.cpuPercent},
                                   {"lagMs", s.uiLagMs}, {"availMb", qint64(s.sysAvailMb)}, {"awakeTabs", s.awakeTabs}, {"openTabs", s.openTabs}});
    const auto& t = AdaptivePerformance::instance()->thresholds();
    const QJsonObject o{{"exported", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                        {"environment", Diagnostics::environmentSnapshot()},
                        {"thresholds", QJsonObject{{"tier", t.tier}, {"engineWarnMb", qint64(t.engineWarnMb)}, {"atlasUiBudgetMb", qint64(t.atlasUiBudgetMb)},
                                                   {"freeRamWarn", t.freeRamWarn}, {"cpuWarn", t.cpuWarn}, {"lagWarnMs", t.lagWarnMs}}},
                        {"startupMs", AdaptivePerformance::instance()->startupMs()},
                        {"samples", samples}};
    QFile out(f);
    if (out.open(QIODevice::WriteOnly)) out.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
}

void DiagnosticsPanel::mousePressEvent(QMouseEvent* e) { m_drag = e->globalPosition().toPoint() - frameGeometry().topLeft(); }
void DiagnosticsPanel::mouseMoveEvent(QMouseEvent* e) { if (e->buttons() & Qt::LeftButton) move(e->globalPosition().toPoint() - m_drag); }

} // namespace sb
