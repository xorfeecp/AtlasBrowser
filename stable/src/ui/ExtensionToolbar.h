#pragma once
#include <QPointer>
#include <QUrl>
#include <QWidget>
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
class ExtensionPopupHost : public QWidget {
    Q_OBJECT
public:
    static void open(const QString& profileId, const QUrl& popupUrl, const QRect& anchorGlobal, QWidget* owner);
    static void closeAll();
    static bool isOpenFor(const QUrl& url);
    static inline std::function<void(const QUrl&)> openUrlHandler;   // links the popup opens become normal tabs

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    ExtensionPopupHost(const QString& profileId, const QUrl& url, QWidget* owner);
    void fitToContent();
    void place();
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
    void refreshVisibility();            // hidden with no buttons, and while the header is in Zen mode

signals:
    void openUrl(const QUrl& url);          // options pages open as a normal tab

private:
    void rebuild();
    QString m_profile;
    QHBoxLayout* m_lay = nullptr;
    int m_shown = 0;
};

} // namespace sb
