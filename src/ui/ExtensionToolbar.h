#pragma once
#include <QPointer>
#include <QUrl>
#include <QWidget>
#include <QTimer>
#include <functional>

class QHBoxLayout;
class QToolButton;

namespace sb {

class WebView;

// Borderless frame anchored under a toolbar button that hosts an extension's action popup
// (chrome-extension://<id>/<default_popup>) in a child WebView2 of the *same* profile — so it shares the profile's
// ICoreWebView2Environment and user-data folder, and chrome.storage / runtime messaging reach the extension's
// background worker. The frame sizes itself to the popup's content (25..800 x 25..600 px, like Chrome) and closes on
// Esc, a click elsewhere or when Atlas loses focus.
//
// Lifecycle (redesign): the popup's own content runs in a WebView2 child window that belongs to another process, so
// Qt's idea of focus and "application active" is unreliable for it (clicking inside the popup used to read as focus
// leaving the app and closed it). The popup now closes only on Esc, window.close(), a click on another Atlas
// surface, or when Windows' foreground window is neither the popup nor something it owns (a file picker, an alert).
// That check runs on a 150 ms poll with a short grace period after opening.
//
// Active tab: in WebView2 every WebView counts as its own tab, so inside a popup chrome.tabs.query({active: true,
// currentWindow: true}) used to return the popup itself and the extension acted on the wrong "page". A document
// script in the popup answers that query with the tab showing the page the user was on.
class ExtensionPopupHost : public QWidget {
    Q_OBJECT
public:
    static void open(const QString& profileId, const QUrl& popupUrl, const QRect& anchorGlobal, QWidget* owner);
    static void closeAll();
    static bool isOpenFor(const QUrl& url);
    static inline std::function<void(const QUrl&)> openUrlHandler;   // links the popup opens become normal tabs
    static inline std::function<QUrl()> activePageProvider;           // the page the popup acts on
    static ExtensionPopupHost* current();                             // tests / diagnostics
    WebView* view() const { return m_view; }
    static QString activeTabShim(const QUrl& pageUrl);

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    ExtensionPopupHost(const QString& profileId, const QUrl& url, QWidget* owner);
    void fitToContent();
    void place();
    void pollForeground();
    QTimer* m_fgPoll = nullptr;
    qint64 m_openedAt = 0;
    int m_awayTicks = 0;
    WebView* m_view = nullptr;
    QUrl m_url;
    QRect m_anchor;
    QPointer<QWidget> m_owner;
    QSize m_content{360, 120};
};

// Header strip of 28x28 extension buttons (one per enabled extension of the current profile, up to six; the rest stay
// in the puzzle popover). Left-click opens the action popup (or the options page when there is no popup); right-click
// offers Options / Disable / Remove.
class ExtensionToolbar : public QWidget {
    Q_OBJECT
public:
    explicit ExtensionToolbar(QWidget* parent = nullptr);
    void setProfile(const QString& profileId);
    QString profileId() const { return m_profile; }
    void refreshVisibility();            // asks the toolbar to re-fit (it decides visibility: Zen, room, content)
    int buttonCount() const { return m_shown; }

signals:
    void contentChanged();
    void openUrl(const QUrl& url);          // options pages open as a normal tab

private:
    void rebuild();
    QString m_profile;
    QHBoxLayout* m_lay = nullptr;
    int m_shown = 0;
};

} // namespace sb
