#include "ui/FavoritesGrid.h"
#include <algorithm>
#include "ui/Theme.h"
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace sb {

static const char* kPinMime2 = "application/x-sb-pin";
static const char* kTabMime2 = "application/x-sb-tab";

class FavTile : public QWidget {
public:
    FavTile(FavoritesGrid* grid, const FavItem& it, QWidget* parent) : QWidget(parent), m_grid(grid), m_item(it) {
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::PointingHandCursor);
        setMouseTracking(true);
        setFocusPolicy(Qt::NoFocus);
        setToolTip(it.title);
        setContextMenuPolicy(Qt::NoContextMenu);
    }
    const FavItem& item() const { return m_item; }
    FavStyle style = FavStyle::Row;

protected:
    void enterEvent(QEnterEvent*) override { m_hover = true; update(); }
    void leaveEvent(QEvent*) override { m_hover = false; m_down = false; update(); }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton) { m_down = true; m_press = e->pos(); update(); }
        else if (e->button() == Qt::RightButton) emit_context(e->globalPosition().toPoint());
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (!(e->buttons() & Qt::LeftButton) || !m_down) return;
        if ((e->pos() - m_press).manhattanLength() < QApplication::startDragDistance()) return;
        m_down = false;
        auto* mime = new QMimeData;
        mime->setData(kPinMime2, m_item.id.toUtf8());
        auto* drag = new QDrag(this);
        drag->setMimeData(mime);
        QPixmap pm = grab();
        drag->setPixmap(pm.scaledToWidth(std::min(pm.width(), 96), Qt::SmoothTransformation));
        drag->setHotSpot(QPoint(pm.width() / 2, pm.height() / 2) * std::min(1.0, 96.0 / pm.width()));
        m_grid->m_dragging = true;
        drag->exec(Qt::MoveAction);
        m_grid->endDrag();
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::LeftButton && m_down && rect().contains(e->pos())) {
            m_down = false;
            emit_open(QApplication::keyboardModifiers() & Qt::ControlModifier);
        }
        m_down = false;
        update();
    }
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        // Soft tiles in the canvas (no outline); the open site's tile is lifted onto the page's white.
        QPainterPath path;
        path.addRoundedRect(r, 12, 12);
        QColor bg = m_item.active ? th->surface() : th->palette().fill;
        if (m_down) bg = th->fillHover();
        else if (m_hover && !m_item.active) bg = th->palette().fillHover;
        if (m_item.active && !th->dark()) {
            p.fillPath(path.translated(0, 1), QColor(0, 0, 0, 14));
        }
        p.fillPath(path, bg);
        if (m_item.active) { p.setPen(QPen(th->hairline(), 1)); p.drawPath(path); }

        const QIcon icon = m_item.icon;
        // Dark theme: black site icons (GitHub, Notion, X) sit on a small light square so they stay visible.
        const auto chip = [&](const QRect& r) {
            if (!th->dark()) return;
            QPainterPath c;
            c.addRoundedRect(QRectF(r).adjusted(-3, -3, 3, 3), 6, 6);
            p.fillPath(c, QColor(244, 246, 250));
        };
        if (style == FavStyle::IconOnly) {
            chip(QRect((width() - 20) / 2, (height() - 20) / 2, 20, 20));
            icon.paint(&p, QRect((width() - 20) / 2, (height() - 20) / 2, 20, 20));
        } else if (style == FavStyle::Row) {
            const QFont f = th->uiFont(13, QFont::Medium);
            p.setFont(f);
            const int pad = 12;
            chip(QRect(pad, (height() - 18) / 2, 18, 18));
            icon.paint(&p, QRect(pad, (height() - 18) / 2, 18, 18));
            const int tx = pad + 18 + 8;
            p.setPen(th->text());
            p.drawText(QRect(tx, 0, width() - tx - pad, height()), Qt::AlignVCenter | Qt::AlignLeft,
                       QFontMetrics(f).elidedText(m_item.title, Qt::ElideRight, width() - tx - pad));
        } else {
            chip(QRect((width() - 22) / 2, 9, 22, 22));
            icon.paint(&p, QRect((width() - 22) / 2, 9, 22, 22));
            const QFont f = th->uiFont(11, QFont::Medium);
            p.setFont(f);
            p.setPen(th->text2());
            p.drawText(QRect(6, 33, width() - 12, 16), Qt::AlignHCenter | Qt::AlignVCenter,
                       QFontMetrics(f).elidedText(m_item.title, Qt::ElideRight, width() - 12));
        }
        if (m_item.badge > 0) {                          // unread count, top-right corner
            const QString t = m_item.badge > 99 ? QStringLiteral("99+") : QString::number(m_item.badge);
            QFont bf = th->uiFont(10, QFont::Bold);
            const int bw = std::max(16, QFontMetrics(bf).horizontalAdvance(t) + 8);
            const QRectF br(width() - bw - 3, 3, bw, 16);
            p.setPen(QPen(th->surface(), 1.5));
            p.setBrush(QColor("#EF4444"));
            p.drawRoundedRect(br, 8, 8);
            p.setFont(bf); p.setPen(Qt::white);
            p.drawText(br, Qt::AlignCenter, t);
        } else if (m_item.open && !m_item.active) {     // tiny dot: this favourite has a live tab
            p.setPen(Qt::NoPen);
            p.setBrush(th->muted());
            p.drawEllipse(QPointF(width() - 8, 8), 2.5, 2.5);
        }
    }

private:
    void emit_open(bool newTab) { emit m_grid->openRequested(m_item.id, newTab); }
    void emit_context(const QPoint& g) { emit m_grid->contextRequested(m_item.id, g); }
    FavoritesGrid* m_grid;
    FavItem m_item;
    bool m_hover = false, m_down = false;
    QPoint m_press;
};

FavoritesGrid::FavoritesGrid(QWidget* parent) : QWidget(parent) {
    setAcceptDrops(true);
    setFocusPolicy(Qt::NoFocus);
}

void FavoritesGrid::setItems(const QList<FavItem>& items) {
    if (m_dragging) { m_pending = items; m_hasPending = true; return; }   // never delete the tile that is being dragged
    m_items = items;
    qDeleteAll(m_tiles);
    m_tiles.clear();
    m_geom = m_rail ? favGeometryRail(int(items.size())) : favGeometry(int(items.size()));
    for (const auto& it : items) {
        auto* t = new FavTile(this, it, this);
        t->style = m_geom.style;
        t->setToolTip(it.badge > 0 ? QString("%1 (%2)").arg(it.title).arg(it.badge) : it.title);
        t->show();
        m_tiles << t;
    }
    setFixedHeight(m_geom.totalHeight());
    layoutTiles();
}

void FavoritesGrid::resizeEvent(QResizeEvent*) { layoutTiles(); }

void FavoritesGrid::layoutTiles() {
    const int W = width();
    for (int i = 0; i < m_tiles.size(); ++i) {
        const int col = i % m_geom.cols, row = i / m_geom.cols;
        m_tiles[i]->setGeometry(favColX(m_geom, W, col), row * (m_geom.tileH + m_geom.gap),
                                favColWidth(m_geom, W, col), m_geom.tileH);
    }
}

QList<QPair<QString, QRect>> FavoritesGrid::tileRects() const {
    QList<QPair<QString, QRect>> out;
    for (auto* t : m_tiles)
        if (t->isVisible()) out.push_back({t->item().id, QRect(t->mapToGlobal(QPoint(0, 0)), t->size())});
    return out;
}

int FavoritesGrid::indexAt(const QPoint& p) const {
    // Insertion index = nearest tile centre (works across rows and for the short last row).
    int best = int(m_tiles.size());
    qint64 bestD = Q_INT64_C(1) << 60;
    for (int i = 0; i < m_tiles.size(); ++i) {
        const QPoint c = m_tiles[i]->geometry().center();
        const qint64 d = qint64(c.x() - p.x()) * (c.x() - p.x()) + qint64(c.y() - p.y()) * (c.y() - p.y());
        if (d < bestD) { bestD = d; best = p.x() > c.x() ? i + 1 : i; }
    }
    return best;
}

void FavoritesGrid::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasFormat(kPinMime2) || e->mimeData()->hasFormat(kTabMime2)) e->acceptProposedAction();
}
void FavoritesGrid::dragMoveEvent(QDragMoveEvent* e) {
    m_dropIndex = indexAt(e->position().toPoint());
    update();
    e->acceptProposedAction();
}
void FavoritesGrid::dragLeaveEvent(QDragLeaveEvent*) { m_dropIndex = -1; update(); }

void FavoritesGrid::dropEvent(QDropEvent* e) {
    const int at = indexAt(e->position().toPoint());
    m_dropIndex = -1;
    update();
    if (e->mimeData()->hasFormat(kTabMime2)) {
        emit tabDropped(QString::fromUtf8(e->mimeData()->data(kTabMime2)));
    } else if (e->mimeData()->hasFormat(kPinMime2)) {
        const QString id = QString::fromUtf8(e->mimeData()->data(kPinMime2));
        QStringList ids;
        for (const auto& it : m_items) ids << it.id;
        const int from = int(ids.indexOf(id));
        if (from >= 0) {
            ids.removeAt(from);
            ids.insert(std::clamp(at > from ? at - 1 : at, 0, int(ids.size())), id);
            emit reordered(ids);
        }
    }
    e->acceptProposedAction();
}

void FavoritesGrid::paintEvent(QPaintEvent*) {
    if (m_dropIndex < 0 || m_tiles.isEmpty()) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Theme::instance()->accent());
    QRect r;
    if (m_dropIndex < m_tiles.size()) { const QRect g = m_tiles[m_dropIndex]->geometry(); r = QRect(g.left() - 5, g.top() + 4, 3, g.height() - 8); }
    else { const QRect g = m_tiles.last()->geometry(); r = QRect(g.right() + 3, g.top() + 4, 3, g.height() - 8); }
    p.drawRoundedRect(r, 1.5, 1.5);
}

} // namespace sb
