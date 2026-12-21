#pragma once
#include <QHBoxLayout>
#include <QWidget>

namespace sb {

// A small white pill that floats over one corner of the main window. It is its own top-level (owned, non-activating)
// window because the WebView2 pages are native child windows that Qt widgets cannot be painted over.
// Used for the caption buttons (top-right) and the single sidebar-expand button (top-left, only while the sidebar is hidden).
class CornerOverlay : public QWidget {
    Q_OBJECT
public:
    CornerOverlay(QWidget* mainWindow, Qt::Corner corner, QPoint inset);
    QHBoxLayout* layout() const { return m_lay; }
    void reposition();
    void setBare(bool on) { m_bare = on; update(); }   // no card: just the buttons (caption controls)
          // call after the owner moved / resized / changed state
    bool wanted() const { return m_wanted; }
    void setWanted(bool on); // visibility requested by the shell; actually shown only while the owner is visible
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
private:
    QWidget* m_owner;
    Qt::Corner m_corner;
    QPoint m_inset;
    bool m_bare = false;
    QHBoxLayout* m_lay;
    bool m_wanted = false;
};

} // namespace sb
