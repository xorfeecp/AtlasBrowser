#pragma once
#include "ui/FavLayout.h"
#include <QIcon>
#include <QList>
#include <QWidget>

namespace sb {

struct FavItem {
    QString id, title, url;
    QIcon icon;
    bool open = false;      // has an open tab
    bool active = false;    // is the active tab
    int badge = 0;          // unread count parsed from the page title, e.g. "Inbox (3)"
};

class FavTile;

// Arc-style pinned grid. Tiles are positioned by hand from FavLayout.h so the column widths are exact at any sidebar width.
class FavoritesGrid : public QWidget {
    Q_OBJECT
public:
    explicit FavoritesGrid(QWidget* parent = nullptr);
    void setItems(const QList<FavItem>& items);
    void setRail(bool on) { if (m_rail != on) { m_rail = on; setItems(m_items); } }
    int heightForCount() const { return m_geom.totalHeight(); }
    // (favourite id, tile rect in global coordinates) in grid order: used by the Ctrl-hold number badges.
    QList<QPair<QString, QRect>> tileRects() const;

signals:
    void openRequested(const QString& id, bool newTab);
    void contextRequested(const QString& id, const QPoint& globalPos);
    void reordered(const QStringList& ids);
    void tabDropped(const QString& tabId);

protected:
    void resizeEvent(QResizeEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;
    void paintEvent(QPaintEvent*) override;

private:
    friend class FavTile;
    void layoutTiles();
    int indexAt(const QPoint& p) const;
    void endDrag() { m_dragging = false; if (m_hasPending) { m_hasPending = false; setItems(m_pending); } }
    bool m_dragging = false, m_hasPending = false;
    QList<FavItem> m_pending;

    QList<FavItem> m_items;
    QList<FavTile*> m_tiles;
    FavGeom m_geom;
    int m_dropIndex = -1;
    bool m_rail = false;
};

} // namespace sb
