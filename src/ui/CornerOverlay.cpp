#include "ui/CornerOverlay.h"
#include "ui/Theme.h"
#include <QPainter>
#include <QWindow>
#include <QMouseEvent>

namespace sb {

CornerOverlay::CornerOverlay(QWidget* mainWindow, Qt::Corner corner, QPoint inset)
    : QWidget(mainWindow, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint | Qt::WindowDoesNotAcceptFocus),
      m_owner(mainWindow), m_corner(corner), m_inset(inset) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFocusPolicy(Qt::NoFocus);
    m_lay = new QHBoxLayout(this);
    m_lay->setContentsMargins(3, 3, 3, 3);
    m_lay->setSpacing(2);
}

void CornerOverlay::setWanted(bool on) {
    m_wanted = on;
    const bool show = on && m_owner->isVisible() && !m_owner->isMinimized();
    if (show) { adjustSize(); reposition(); if (!isVisible()) QWidget::show(); raise(); }
    else hide();
}

void CornerOverlay::reposition() {
    if (!m_wanted) return;
    adjustSize();
    const QRect g = m_owner->geometry();
    const bool right = m_corner == Qt::TopRightCorner || m_corner == Qt::BottomRightCorner;
    const int x = right ? g.right() + 1 - width() - m_inset.x() : g.left() + m_inset.x();
    move(x, g.top() + m_inset.y());
}

void CornerOverlay::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (m_bare) {                       // alpha 1 keeps the gaps clickable (fully transparent layered pixels are click-through)
        p.fillRect(rect(), QColor(255, 255, 255, 1));
        return;
    }
    p.setBrush(th->surface());
    p.setPen(QPen(th->hairline(), 1));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
}

void CornerOverlay::mousePressEvent(QMouseEvent* e) {
    // Blank area of the pill drags the window.
    if (e->button() == Qt::LeftButton && m_owner->windowHandle()) m_owner->windowHandle()->startSystemMove();
}

} // namespace sb
