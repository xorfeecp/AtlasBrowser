#pragma once
#include "core/WebView.h"
#include <QWidget>
#include <QDateTime>
#include <QPointer>
#include <QPixmap>
#include <QIcon>

class QStackedLayout;

namespace sb { class StartPage; }

namespace sb {

// One tab. The WebView is created lazily (restored and suspended tabs cost
// no renderer until they are shown). A second, lazily created WebView shows
// Reading mode on top of the page.
class BrowserTab : public QWidget {
    Q_OBJECT
public:
    BrowserTab(const QString& spaceId, const QString& profileId, const QUrl& url, bool inPrivate,
               QWidget* parent = nullptr);
    // Promote an existing view (e.g. from Peek) into a tab.
    BrowserTab(const QString& spaceId, WebView* adopt, QWidget* parent = nullptr);
    // Become the target of a window.open() from another tab.
    BrowserTab(const QString& spaceId, const QString& profileId, bool inPrivate,
               com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args, QWidget* parent = nullptr);

    QString id() const { return m_id; }
    void setId(const QString& id) { m_id = id; }
    QString spaceId() const { return m_spaceId; }
    void setSpaceId(const QString& s) { m_spaceId = s; }
    QString groupId() const { return m_groupId; }
    void setGroupId(const QString& g) { m_groupId = g; emit changed(); }
    QString pinId() const { return m_pinId; }
    void setPinId(const QString& p) { m_pinId = p; }
    QString profileId() const { return m_profileId; }
    bool isPrivate() const { return m_private; }

    bool keepAwake() const { return m_keepAwake; }
    void setKeepAwake(bool on) { m_keepAwake = on; emit changed(); }
    QDateTime lastActive() const { return m_lastActive; }

    QUrl url() const;
    QString title() const;
    QIcon icon() const;
    void setRestoredState(const QUrl& url, const QString& title) { m_url = url; m_title = title; }
    // Double-click rename in the sidebar: a custom title replaces the page title until cleared (empty).
    QString customTitle() const { return m_customTitle; }
    void setCustomTitle(const QString& t) { m_customTitle = t; emit changed(); }
    // 0..1, reported by bootstrap.js while the page scrolls (drawn as a fill in the active tab card).
    double scrollProgress() const { return m_scroll; }
    void setScrollProgress(double p) { m_scroll = p; }

    WebView* view() const { return m_view; }
    WebView* ensureView();
    WebView* takeView();               // detach (used by Picture-in-Picture)
    void restoreView(WebView* v);

    void activate();                   // creates/resumes the page and marks it active
    void deactivate();
    bool isSuspended() const { return m_sleeping || (m_view && m_view->isSuspended()); }

    // ---- Smart tab sleeping: a background tab left alone releases its whole ICoreWebView2Controller (renderer and
    // all) after saving URL, title, favicon, scroll position and a thumbnail. activate() rebuilds it on the same URL
    // and scrolls back. Returns false when the tab can't sleep now (playing audio, downloading, private, no page).
    bool sleep();
    bool isSleeping() const { return m_sleeping; }
    // Small page snapshot (440px wide JPEG, drawn at 220px) for hover previews and sleeping tabs.
    QPixmap thumbnail() const { return m_thumb; }
    void captureThumbnail();
    bool isPlayingAudio() const { return m_view && m_view->isPlayingAudio(); }

    bool isBlank() const { return !m_view && m_url.isEmpty(); }   // shows the start page, no renderer yet
    bool readerShown() const;
    void showReader(const QString& html);
    void hideReader();

signals:
    void changed();
    void viewCreated(sb::WebView* view);
    void startAction(const QString& id);

protected:
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;

private:
    void init();
    void adoptView(WebView* v);

    QString m_id, m_spaceId, m_groupId, m_pinId, m_profileId;
    bool m_private = false, m_keepAwake = false;
    QDateTime m_lastActive;
    QUrl m_url;
    QString m_title;
    QString m_customTitle;
    double m_scroll = 0;
    bool m_sleeping = false;
    double m_wakeScroll = -1;          // scroll fraction to restore once the rebuilt page has loaded
    QPixmap m_thumb;
    QIcon m_savedIcon;
    QPointer<WebView> m_view;
    QPointer<WebView> m_reader;
    QStackedLayout* m_stack = nullptr;
    StartPage* m_start = nullptr;
    com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> m_newWindowArgs;
};

} // namespace sb
