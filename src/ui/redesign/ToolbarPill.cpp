#include "ui/redesign/ToolbarPill.h"
#include <QPainter>

namespace sb {

ToolbarPill::ToolbarPill(Theme::Glyph glyph, const QString& text, QWidget* parent) : QAbstractButton(parent), m_glyph(glyph), m_label(text) {
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setFixedHeight(30);
    setAccessibleName(text);
    connect(Theme::instance(), &Theme::changed, this, [this] { updateGeometry(); update(); });
}

void ToolbarPill::setLabel(const QString& t) {
    if (t == m_label) return;
    m_label = t;
    updateGeometry();
    update();
}

QSize ToolbarPill::sizeHint() const {
    if (m_label.isEmpty()) return {36, 30};
    const QFontMetrics fm(Theme::instance()->uiFont(12, QFont::Medium));
    return {11 + 16 + 7 + fm.horizontalAdvance(m_label) + 12, 30};
}

void ToolbarPill::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    const auto& pal = th->palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal rad = 10;
    // Ghost button like every other toolbar control: no outline at rest, a soft fill on hover, accent when on.
    QColor fill = Qt::transparent, border = Qt::transparent;
    if (m_active) { fill = pal.accentSoft; }
    else if (isDown()) fill = pal.fillHover;
    else if (m_hover) fill = pal.hover;
    p.setPen(QPen(border, 1));
    p.setBrush(fill);
    p.drawRoundedRect(r, rad, rad);
    const QColor ink = m_warn ? pal.warning : m_iconColor.isValid() ? m_iconColor : m_active ? pal.accent : pal.text2;
    const qreal x = m_label.isEmpty() ? (width() - 16) / 2.0 : 11;
    Theme::drawGlyph(p, m_glyph, QRectF(x, (height() - 16) / 2.0, 16, 16), ink);
    if (!m_label.isEmpty()) {
        p.setPen(m_warn ? pal.warning : pal.text);
        p.setFont(th->uiFont(12, QFont::Medium));
        p.drawText(QRectF(11 + 16 + 7, 0, width() - 11 - 16 - 7 - 8, height()), Qt::AlignLeft | Qt::AlignVCenter, m_label);
    }
    if (m_dot) {
        p.setPen(QPen(pal.canvasBase, 1.5));
        p.setBrush(pal.accent);
        p.drawEllipse(QPointF(width() - 8.5, 7.5), 3.2, 3.2);
    }
}

} // namespace sb
