#pragma once
#include <QHash>
#include <QPointer>
#include <QWidget>

class QSplitter;

namespace sb {

class BrowserTab;

// 2–4 tabs side by side as 12px-radius cards with 6px draggable gutters (2x2 grid for four). Each pane has a 28px
// mini-header: favicon, domain + path, Swap Panes and Close Pane; the focused pane gets an accent outline.
class SplitView : public QWidget {
    Q_OBJECT
public:
    explicit SplitView(QWidget* parent = nullptr);

    QList<BrowserTab*> tabs() const;
    bool contains(BrowserTab* t) const { return tabs().contains(t); }
    bool addTab(BrowserTab* t);              // false when already 4
    void removeTab(BrowserTab* t);           // hands the tab back (unparented)
    QList<BrowserTab*> releaseAll();
    BrowserTab* focusedTab() const { return m_focused; }
    void setFocusedTab(BrowserTab* t);
    void swapPanes(BrowserTab* t);           // swaps t with its neighbour (two panes: left <-> right)

    QList<int> sizes() const;
    void setSizes(const QList<int>& s);

signals:
    void focusedTabChanged(sb::BrowserTab* tab);
    void closePaneRequested(sb::BrowserTab* tab);

protected:
    void paintEvent(QPaintEvent*) override;

private:
    void relayout();
    QWidget* pane(BrowserTab* t);
    QList<QPointer<BrowserTab>> m_tabs;
    QPointer<BrowserTab> m_focused;
    QSplitter* m_outer = nullptr;
    QHash<BrowserTab*, QWidget*> m_panes;
};

} // namespace sb
