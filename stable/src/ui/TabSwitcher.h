#pragma once
#include <QPointer>
#include <QTimer>
#include <QWidget>

namespace sb {

class BrowserTab;

// Ctrl+Tab most-recently-used switcher. A floating card (top-level, so it can sit above the native WebView2 page)
// lists the space's tabs in MRU order; every extra Tab press moves the highlight, releasing Ctrl switches.
// Ctrl is polled with QGuiApplication::queryKeyboardModifiers() because the key-up usually lands in the page's HWND.
class TabSwitcher : public QWidget {
    Q_OBJECT
public:
    explicit TabSwitcher(QWidget* owner);
    void open(const QList<BrowserTab*>& mru, int startIndex, const QRect& overGlobal);
    void step(int delta);
    void cancel();

signals:
    void chosen(sb::BrowserTab* tab);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    void commit();
    QRect rowRect(int i) const;
    QList<QPointer<BrowserTab>> m_tabs;
    int m_index = 0;
    QTimer m_poll;
    QWidget* m_owner;
};

} // namespace sb
