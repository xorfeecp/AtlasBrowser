#include "ui/redesign/ResourceIndicator.h"
#include "app/Edition.h"
#include "storage/Database.h"
#include "ui/Theme.h"
#include <QPainter>
#include <QPainterPath>

namespace sb {

ResourceIndicator::ResourceIndicator(QWidget* parent) : QAbstractButton(parent) {
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setFixedHeight(24);
    m_text = QStringLiteral("— MB");
    setAccessibleName(tr("Memory used by Atlas"));
    connect(Theme::instance(), &Theme::changed, this, [this] { updateGeometry(); update(); });
}

QString ResourceIndicator::format(quint64 mb) {
    if (mb < 1000) return QStringLiteral("%1 MB").arg(mb);
    return QStringLiteral("%1 GB").arg(QString::number(mb / 1024.0, 'f', mb < 10 * 1024 ? 1 : 0));
}

QString ResourceIndicator::styleKey() {
    if (!EditionManager::instance()->is(Edition::Premium)) return "memory";
    return Database::setting("toolbar.ramStyle", "memory").toString();
}

void ResourceIndicator::setSample(const PerfPolicy::Sample& s, bool pressure) {
    const quint64 total = s.atlasMb + s.engineMb;
    const QString style = styleKey();
    QString text = format(total);
    if (style == "cpu") text += QStringLiteral(" · %1%").arg(qRound(s.cpuPercent));
    else if (style == "split") text = QStringLiteral("%1 + %2").arg(s.atlasMb).arg(format(s.engineMb));
    m_pressure = pressure;
    QString tip = tr("Atlas interface: %1 MB\nWeb pages, extensions and engine: %2 MB\nTotal: %3")
                      .arg(s.atlasMb).arg(s.engineMb).arg(format(total));
    tip += "\n" + tr("Free memory: %1 of %2").arg(format(s.sysAvailMb), format(s.sysTotalMb));
    tip += "\n" + tr("Tabs awake: %1 of %2").arg(s.awakeTabs).arg(s.openTabs);
    if (EditionManager::instance()->is(Edition::Premium)) tip += "\n" + tr("Processor: %1%").arg(QString::number(s.cpuPercent, 'f', 1));
    if (s.leanActive) tip += "\n" + tr("Lean Mode is on");
    tip += "\n" + tr("Updated every %1 seconds · click for details").arg(s.leanActive ? 15 : 10);
    setToolTip(tip);
    if (text != m_text) {
        m_text = text;
        updateGeometry();               // the toolbar re-fits on LayoutRequest
    }
    update();
}

QSize ResourceIndicator::sizeHint() const {
    const QFontMetrics fm(Theme::instance()->uiFont(12, QFont::Medium));
    return {8 + 8 + 6 + fm.horizontalAdvance(m_text) + 10, 24};      // pad, dot, gap, text, pad
}

void ResourceIndicator::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    const auto& pal = th->palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    p.setPen(QPen(pal.hairline, 1));
    p.setBrush(m_hover || isDown() ? pal.hover : Qt::transparent);
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    p.setPen(Qt::NoPen);
    p.setBrush(m_pressure ? pal.warning : pal.success);
    p.drawEllipse(QPointF(8 + 4, r.center().y()), 3.5, 3.5);
    p.setPen(m_pressure ? pal.warning : pal.text2);
    p.setFont(th->uiFont(12, QFont::Medium));
    p.drawText(QRectF(8 + 8 + 6, 0, width() - 22, height()), Qt::AlignLeft | Qt::AlignVCenter, m_text);
}

} // namespace sb
