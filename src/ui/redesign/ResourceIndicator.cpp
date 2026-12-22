#include "ui/redesign/ResourceIndicator.h"
#include "app/Edition.h"
#include "storage/Database.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace sb {

namespace {
class Bar : public QWidget {
public:
    explicit Bar(QWidget* parent) : QWidget(parent) { setFixedHeight(6); }
    double value = 0;
    bool warn = false;
protected:
    void paintEvent(QPaintEvent*) override {
        const auto& pal = Theme::instance()->palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(pal.track);
        p.drawRoundedRect(rect(), 3, 3);
        p.setBrush(warn ? pal.warning : pal.accent);
        p.drawRoundedRect(QRectF(0, 0, std::max(6.0, width() * std::clamp(value, 0.0, 1.0)), height()), 3, 3);
    }
};
} // namespace

// "Memory usage" details, opened from the indicator (or from the ⋮ menu when the indicator doesn't fit).
class ResourcePopover : public FloatCard {
public:
    ResourcePopover(QWidget* owner, ResourceIndicator* ind) : FloatCard(owner, 280, true), m_ind(ind) {
        auto* th = Theme::instance();
        setCardMargins(16, 14, 16, 12);
        body()->setSpacing(8);
        auto* title = new QLabel(tr("Memory usage"), this);
        title->setFont(th->uiFont(13, QFont::DemiBold));
        body()->addWidget(title);
        m_total = new QLabel(this);
        m_total->setFont(th->uiFont(18, QFont::DemiBold));
        body()->addWidget(m_total);
        m_bar = new Bar(this);
        body()->addWidget(m_bar);
        auto* grid = new QGridLayout;
        grid->setHorizontalSpacing(12);
        grid->setVerticalSpacing(4);
        for (int i = 0; i < 4; ++i) {
            m_names[i] = new QLabel(this);
            m_values[i] = new QLabel(this);
            m_names[i]->setFont(th->uiFont(12));
            m_values[i]->setFont(th->uiFont(12, QFont::Medium));
            m_values[i]->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            grid->addWidget(m_names[i], i, 0);
            grid->addWidget(m_values[i], i, 1);
        }
        body()->addLayout(grid);
        m_note = new QLabel(this);
        m_note->setWordWrap(true);
        m_note->setFont(th->uiFont(11));
        body()->addWidget(m_note);
        m_more = new QPushButton(this);
        m_more->setObjectName("Ghost");
        m_more->setCursor(Qt::PointingHandCursor);
        connect(m_more, &QPushButton::clicked, this, [this] { hide(); if (m_ind && m_ind->openMore) m_ind->openMore(); });
        body()->addWidget(m_more, 0, Qt::AlignLeft);
    }
    void refresh(const PerfPolicy::Sample& s, bool pressure) {
        auto* th = Theme::instance();
        const quint64 total = s.atlasMb + s.engineMb;
        const double share = s.sysTotalMb ? double(total) / double(s.sysTotalMb) : 0;
        m_total->setText(QStringLiteral("%1 / %2 (%3%)").arg(ResourceIndicator::format(total), ResourceIndicator::format(s.sysTotalMb))
                             .arg(qRound(share * 100)));
        m_bar->value = share;
        m_bar->warn = pressure;
        m_bar->update();
        const bool premium = EditionManager::instance()->is(Edition::Premium);
        const QString rows[4][2] = {
            {tr("Atlas"), QStringLiteral("%1 MB").arg(s.atlasMb)},
            {tr("Web pages and extensions (%n process(es))", "", s.pageProcesses), QStringLiteral("%1 MB").arg(s.pagesMb)},
            {tr("Browser engine and GPU"), QStringLiteral("%1 MB").arg(s.engineCoreMb)},
            {premium ? tr("Processor") : tr("Free memory"),
             premium ? QStringLiteral("%1%").arg(QString::number(s.cpuPercent, 'f', 1)) : ResourceIndicator::format(s.sysAvailMb)},
        };
        for (int i = 0; i < 4; ++i) {
            m_names[i]->setText(rows[i][0]);
            m_values[i]->setText(rows[i][1]);
            m_names[i]->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
        }
        m_note->setText(tr("%1 of %2 tabs awake%3. Updated every %4 seconds.")
                            .arg(s.awakeTabs).arg(s.openTabs).arg(s.leanActive ? tr(", Lean Mode on") : QString())
                            .arg(s.leanActive ? 15 : 10));
        m_note->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        m_more->setText(premium ? tr("Open diagnostics") : tr("Performance settings"));
        adjustSize();
    }
    void openAt(QWidget* anchor, const QRect& bounds) {
        adjustSize();
        const QRect a(anchor->mapToGlobal(QPoint(0, 0)), anchor->size());
        const int pad = 14;
        QPoint card(a.right() - (width() - 2 * pad) + 1, a.bottom() + 6);
        if (bounds.isValid())
            card.setX(std::clamp(card.x(), bounds.left() + 6, std::max(bounds.left() + 6, bounds.right() - (width() - 2 * pad) - 6)));
        showAt(card);
    }
private:
    QPointer<ResourceIndicator> m_ind;
    QLabel* m_total;
    Bar* m_bar;
    QLabel* m_names[4];
    QLabel* m_values[4];
    QLabel* m_note;
    QPushButton* m_more;
};

ResourceIndicator::ResourceIndicator(QWidget* parent) : ToolbarPill(Theme::Cpu, QStringLiteral("RAM — MB"), parent) {
    setAccessibleName(tr("Memory used by Atlas"));
    connect(this, &QAbstractButton::clicked, this, [this] {
        if (m_pop && (m_pop->isVisible() || m_pop->justClosed())) { m_pop->hide(); return; }
        openDetails(this);
    });
}

QString ResourceIndicator::format(quint64 mb) {
    if (mb < 1000) return QStringLiteral("%1 MB").arg(mb);
    return QStringLiteral("%1 GB").arg(QString::number(mb / 1024.0, 'f', mb < 10 * 1024 ? 1 : 0));
}

QString ResourceIndicator::styleKey() {
    if (!EditionManager::instance()->is(Edition::Premium)) return "memory";
    return Database::setting("toolbar.ramStyle", "memory").toString();
}

QString ResourceIndicator::summary() const {
    const quint64 total = m_sample.atlasMb + m_sample.engineMb;
    if (!m_sample.sysTotalMb) return tr("RAM");
    return tr("RAM %1 (%2%)").arg(format(total)).arg(qRound(100.0 * double(total) / double(m_sample.sysTotalMb)));
}

void ResourceIndicator::setSample(const PerfPolicy::Sample& s, bool pressure) {
    m_sample = s;
    m_pressure = pressure;
    const quint64 total = s.atlasMb + s.engineMb;
    const QString style = styleKey();
    QString text = QStringLiteral("RAM ") + format(total);
    if (style == "cpu") text += QStringLiteral(" · %1%").arg(qRound(s.cpuPercent));
    else if (style == "split") text = QStringLiteral("RAM %1 + %2").arg(s.atlasMb).arg(format(s.engineMb));
    setLabel(text);
    setWarning(pressure);
    setToolTip(tr("Atlas and its pages use %1 of %2. Click for details.").arg(format(total), format(s.sysTotalMb)));
    if (m_pop && m_pop->isVisible()) m_pop->refresh(s, pressure);
}

void ResourceIndicator::openDetails(QWidget* anchor) {
    if (!m_pop) m_pop = new ResourcePopover(window(), this);
    m_pop->refresh(m_sample, m_pressure);
    m_pop->openAt(anchor ? anchor : this, windowRect ? windowRect() : QRect());
}

} // namespace sb
