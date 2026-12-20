#pragma once
#include <QImage>
#include <QPointer>
#include <QRect>
#include <QUrl>
#include <QTimer>
#include <QWidget>

class QLabel;

namespace sb {

class WebView;
class BrowserTab;

// Overlays must be top-level windows: WebView2 renders into a native child
// HWND, which would cover any ordinary (non-native) Qt widget drawn above it.

// Semi-transparent dim layer over the page area. Click to dismiss.
class Backdrop : public QWidget {
    Q_OBJECT
public:
    explicit Backdrop(QWidget* owner);
    void showOver(const QRect& globalRect);
signals:
    void clicked();
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
};

// Peek at a link (Shift+Click): a floating preview panel over the page.
class PeekWindow : public QWidget {
    Q_OBJECT
public:
    PeekWindow(QWidget* owner, const QString& profileId, bool inPrivate);
    void open(const QUrl& url, const QRect& contentGlobalRect);
    WebView* takeView();           // for "promote to tab"
    void dismiss();

signals:
    void promote(sb::WebView* view);
    void closed();

protected:
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    bool handleKey(const QKeySequence& k);
    QWidget* m_owner;
    Backdrop* m_backdrop;
    QPointer<WebView> m_view;
    QLabel* m_urlLabel;
    QWidget* m_body;
};

// Drag-select a region over the page (for Capture → Region).
class RegionSelector : public QWidget {
    Q_OBJECT
public:
    explicit RegionSelector(QWidget* owner);
    void start(const QRect& globalRect);
signals:
    void selected(const QRect& rectInArea);   // logical px relative to the area
    void cancelled();
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
private:
    QPoint m_a, m_b;
    bool m_dragging = false;
};

// Small result window after a capture: preview, Copy, Save PNG.
class CaptureResult : public QWidget {
    Q_OBJECT
public:
    CaptureResult(const QImage& img, const QString& suggestedName, QWidget* owner);
};

// Picture-in-Picture: pops the tab's page into an always-on-top borderless
// window and makes the largest <video> fill it. Closing puts it back.
class PipWindow : public QWidget {
    Q_OBJECT
public:
    explicit PipWindow(BrowserTab* tab);
    ~PipWindow() override;
    BrowserTab* tab() const { return m_tab; }
signals:
    void closed();
protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void closeEvent(QCloseEvent*) override;
    void resizeEvent(QResizeEvent*) override;
private:
    void restore();
    QPointer<BrowserTab> m_tab;
    QPointer<WebView> m_view;
    QWidget* m_controls = nullptr;   // hover controls (PipControls)
    QTimer m_hover;
};

} // namespace sb
