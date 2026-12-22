#include "ui/redesign/SpaceSwitcher.h"
#include "model/Workspace.h"
#include "ui/Theme.h"
#include <QEvent>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <QWheelEvent>

namespace sb {

namespace {
constexpr int kChipH = 26, kGap = 4, kDot = 10, kDotCell = 22, kPadX = 10;
}

SpaceSwitcher::SpaceSwitcher(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(Workspace::instance(), &Workspace::spacesChanged, this, &SpaceSwitcher::refresh);
    connect(Workspace::instance(), &Workspace::currentSpaceChanged, this, &SpaceSwitcher::refresh);
    connect(Theme::instance(), &Theme::changed, this, [this] { layoutItems(); update(); });
    refresh();
}

void SpaceSwitcher::setVertical(bool v) {
    if (m_vertical == v) return;
    m_vertical = v;
    setSizePolicy(v ? QSizePolicy::Preferred : QSizePolicy::Expanding, v ? QSizePolicy::Preferred : QSizePolicy::Fixed);
    updateGeometry();
    layoutItems();
    update();
}

void SpaceSwitcher::refresh() {
    auto* ws = Workspace::instance();
    const QString cur = ws->currentSpaceId();
    m_items.clear();
    for (const Space& s : ws->spaces()) m_items.push_back({s.id, s.name, s.color, s.id == cur, {}, false});
    updateGeometry();
    layoutItems();
    update();
}

QSize SpaceSwitcher::sizeHint() const {
    if (m_vertical) return {kDotCell + 8, int(m_items.size() + 1) * kDotCell + 8};
    return {200, kChipH + 8};
}

int SpaceSwitcher::heightForWidth(int) const { return sizeHint().height(); }

void SpaceSwitcher::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    layoutItems();
}

// The layout decision, in one place: names for every Space if they all fit, else a name for the current one only.
void SpaceSwitcher::layoutItems() {
    const QFont f = Theme::instance()->uiFont(12, QFont::Medium);
    const QFontMetrics fm(f);
    const QRectF area = QRectF(rect()).adjusted(4, 4, -4, -4);
    if (m_vertical) {
        qreal y = area.top();
        for (auto& it : m_items) {
            it.named = false;
            it.rect = QRectF(area.center().x() - kDotCell / 2.0, y, kDotCell, kDotCell);
            y += kDotCell;
        }
        m_add = QRectF(area.center().x() - kDotCell / 2.0, y, kDotCell, kDotCell);
        return;
    }
    auto chipW = [&](const Item& it) { return qreal(kPadX + kDot + 6 + fm.horizontalAdvance(it.name) + kPadX); };
    qreal allNamed = 0;
    for (const auto& it : m_items) allNamed += chipW(it) + kGap;
    const qreal room = area.width() - kDotCell;           // keep room for "+"
    const bool everyName = allNamed <= room;
    qreal x = area.left();
    const qreal y = area.center().y() - kChipH / 2.0;
    for (auto& it : m_items) {
        bool named = everyName || it.current;
        qreal w = named ? chipW(it) : kDotCell;
        if (named && !everyName) {
            // The current Space's name gets the room the dots leave; a name that still can't fit whole is dropped.
            const qreal dots = (m_items.size() - 1) * (kDotCell + kGap);
            if (x + w > area.left() + room - dots) { named = false; w = kDotCell; }
        }
        it.named = named;
        it.rect = QRectF(x, y, w, kChipH);
        x += w + kGap;
    }
    m_add = QRectF(std::min(x, area.right() - kDotCell), y + (kChipH - kDotCell) / 2.0, kDotCell, kDotCell);
}

QList<QRect> SpaceSwitcher::chipRects() const {
    QList<QRect> out;
    for (int i = 0; i < m_items.size() && i < 3; ++i) out << QRect(mapToGlobal(m_items[i].rect.toRect().topLeft()), m_items[i].rect.toRect().size());
    return out;
}

int SpaceSwitcher::hitTest(const QPoint& p) const {
    for (int i = 0; i < m_items.size(); ++i) if (m_items[i].rect.adjusted(-2, -2, 2, 2).contains(p)) return i;
    if (m_add.adjusted(-3, -3, 3, 3).contains(p)) return -2;
    return -1;
}

void SpaceSwitcher::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QFont f = th->uiFont(12, QFont::Medium);
    const QFont fCur = th->uiFont(12, QFont::DemiBold);
    for (int i = 0; i < m_items.size(); ++i) {
        const Item& it = m_items[i];
        const bool hover = i == m_hover;
        if (it.named) {
            QPainterPath path;
            path.addRoundedRect(it.rect.adjusted(0.5, 0.5, -0.5, -0.5), kChipH / 2.0, kChipH / 2.0);
            if (it.current) {
                if (!th->dark()) p.fillPath(path.translated(0, 1), QColor(0, 0, 0, 12));
                p.fillPath(path, th->selected());
                p.setPen(QPen(th->hairline(), 1));
                p.drawPath(path);
            } else if (hover) {
                p.fillPath(path, th->hover());
            }
            p.setPen(Qt::NoPen);
            p.setBrush(it.color);
            p.drawEllipse(QPointF(it.rect.left() + kPadX + kDot / 2.0, it.rect.center().y()), kDot / 2.0 - 1, kDot / 2.0 - 1);
            p.setFont(it.current ? fCur : f);
            p.setPen(it.current ? th->text() : (hover ? th->text() : th->text2()));
            p.drawText(it.rect.adjusted(kPadX + kDot + 6, 0, -kPadX + 2, 0), Qt::AlignVCenter | Qt::AlignLeft, it.name);
        } else {
            const QPointF c = it.rect.center();
            if (hover) { p.setPen(Qt::NoPen); p.setBrush(th->hover()); p.drawEllipse(c, kDotCell / 2.0, kDotCell / 2.0); }
            if (it.current) {
                p.setPen(QPen(it.color, 1.6));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(c, kDot / 2.0 + 3, kDot / 2.0 + 3);
            }
            p.setPen(Qt::NoPen);
            p.setBrush(it.color);
            p.drawEllipse(c, kDot / 2.0, kDot / 2.0);
        }
    }
    // "+": new Space
    if (m_hover == -2) { p.setPen(Qt::NoPen); p.setBrush(th->hover()); p.drawEllipse(m_add.center(), kDotCell / 2.0, kDotCell / 2.0); }
    th->glyph(Theme::Add, 12, m_hover == -2 ? th->text() : th->muted())
        .paint(&p, QRect(int(m_add.center().x()) - 6, int(m_add.center().y()) - 6, 12, 12));
}

bool SpaceSwitcher::event(QEvent* e) {
    if (e->type() == QEvent::ToolTip) {
        auto* he = static_cast<QHelpEvent*>(e);
        const int i = hitTest(he->pos());
        if (i >= 0) QToolTip::showText(he->globalPos(), tr("%1 · Ctrl+%2 · right-click to edit").arg(m_items[i].name).arg(i + 1), this);
        else if (i == -2) QToolTip::showText(he->globalPos(), tr("New Space"), this);
        else QToolTip::hideText();
        return true;
    }
    return QWidget::event(e);
}

void SpaceSwitcher::mouseMoveEvent(QMouseEvent* e) {
    const int h = hitTest(e->position().toPoint());
    if (h != m_hover) { m_hover = h; update(); }
}
void SpaceSwitcher::leaveEvent(QEvent*) { if (m_hover != -1) { m_hover = -1; update(); } }
void SpaceSwitcher::mousePressEvent(QMouseEvent* e) { m_press = hitTest(e->position().toPoint()); }
void SpaceSwitcher::mouseReleaseEvent(QMouseEvent* e) {
    const int h = hitTest(e->position().toPoint());
    if (h != m_press) return;
    if (h == -2 && e->button() == Qt::LeftButton) emit newSpace();
    else if (h >= 0 && e->button() == Qt::RightButton) emit editSpace(m_items[h].id);
    else if (h >= 0 && e->button() == Qt::LeftButton && !m_items[h].current) emit switchSpace(m_items[h].id);
    m_press = -1;
}

void SpaceSwitcher::wheelEvent(QWheelEvent* e) {
    if (m_items.size() < 2) return;
    int cur = 0;
    for (int i = 0; i < m_items.size(); ++i) if (m_items[i].current) cur = i;
    const int dir = e->angleDelta().y() < 0 || e->angleDelta().x() < 0 ? 1 : -1;
    emit switchSpace(m_items[(cur + dir + m_items.size()) % m_items.size()].id);
}

} // namespace sb
