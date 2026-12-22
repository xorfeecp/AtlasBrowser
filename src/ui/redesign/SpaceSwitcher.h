#pragma once
#include <QColor>
#include <QWidget>

namespace sb {

// The Space switcher at the foot of the sidebar: one painted widget that lays itself out for the room it has.
//   wide    every Space as a chip with its name ("Personal  Work  Study"), the current one raised
//   medium  the current Space's chip with its name, the others as coloured dots
//   rail    (the icon column) the Spaces stacked vertically as dots, the current one ringed
// It replaces the old row of three pills plus a cramped "+3 ▾" button, and never cuts a name: a name either fits
// whole or isn't drawn. Click switches, right-click edits, the wheel steps through Spaces, "+" adds one.
class SpaceSwitcher : public QWidget {
    Q_OBJECT
public:
    explicit SpaceSwitcher(QWidget* parent = nullptr);
    void setVertical(bool v);
    void refresh();                         // re-reads Workspace (cheap: no child widgets)
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return {24, 24}; }
    int heightForWidth(int w) const override;
    bool hasHeightForWidth() const override { return m_vertical; }
    QList<QRect> chipRects() const;         // global, for the Ctrl-hold badges (first three Spaces)

signals:
    void switchSpace(const QString& id);
    void editSpace(const QString& id);
    void newSpace();

protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    bool event(QEvent*) override;

private:
    struct Item { QString id, name; QColor color; bool current = false; QRectF rect; bool named = false; };
    void layoutItems();
    int hitTest(const QPoint& p) const;     // index, -2 = "+", -1 = none
    QList<Item> m_items;
    QRectF m_add;
    bool m_vertical = false;
    int m_hover = -1;
    int m_press = -1;
};

} // namespace sb
