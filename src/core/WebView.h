#pragma once
#include "core/ComUtil.h"
#include <QWidget>
#include <QStringList>
#include <QTimer>
#include <QRect>
#include <QUrl>
#include <QIcon>
#include <QPixmap>
#include <QJsonObject>
#include <QKeySequence>
#include <functional>
#include <vector>

namespace sb {

// A QWidget that hosts one ICoreWebView2Controller. The widget is a native
// child window; WebView2 creates its own child HWND inside it, so no browser
// engine binaries are bundled with the app.
class WebView : public QWidget {
    Q_OBJECT
public:
    struct Options {
        QString profileId;
        bool inPrivate = false;
        QUrl initialUrl;
        // When non-null, this view becomes the target of a window.open()
        // (keeps window.opener working for OAuth / sign-in popups).
        com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> newWindowArgs;
        com::ComPtr<ICoreWebView2Deferral> newWindowDeferral;
        bool fixedZoom = false;     // extension popups / service views: always 100%, never Auto-Fit
    };

    explicit WebView(Options opts, QWidget* parent = nullptr);
    ~WebView() override;

    bool isReady() const { return bool(m_core); }
    QString profileId() const { return m_opts.profileId; }
    bool isInPrivate() const { return m_opts.inPrivate; }

    void navigate(const QUrl& url);
    void navigateToString(const QString& html);
    QUrl url() const { return m_url; }
    QString title() const { return m_title; }
    QIcon favicon() const { return m_icon; }
    bool isLoading() const { return m_loading; }
    bool canGoBack() const { return m_canBack; }
    bool canGoForward() const { return m_canForward; }
    QString pageHost() const;

    void goBack();
    void goForward();
    void reload();
    void stop();

    double zoom() const;
    void setZoom(double factor);              // = setManualZoom
    void setManualZoom(double factor);        // remembered per domain in zoom_prefs.json
    void fitToWidth();                        // forget the domain's zoom and fit this pane (Auto-Fit)
    bool zoomIsAutoFit() const;               // no manual zoom for this domain: the pane width decides
    double targetZoom() const;
    void applyZoomPolicy(double explicitFactor = -1.0);

    using JsonCallback = std::function<void(const QString& json)>;
    void executeScript(const QString& js, JsonCallback cb = {});
    // Runs `js` at the start of every document this view loads (before the page's own scripts); may be called
    // before the controller exists (it is registered as soon as it does).
    void addDocumentScript(const QString& js);
    void callDevTools(const QString& method, const QJsonObject& params, JsonCallback cb);
    void openDevTools();
    // Test hook: right-clicks at `pt` (DevTools input) and reports the labels of the context menu WebView2 would show,
    // without showing it. Empty list + "(no event)" when no ContextMenuRequested arrived within 5 s.
    void probeContextMenu(const QPoint& pt, std::function<void(QStringList labels)> done, const QString& pickLabel = {});

    bool isMuted() const { return m_muted; }
    bool isPlayingAudio() const { return m_playing; }
    void setMuted(bool muted);

    bool isSuspended() const { return m_suspended; }
    // Zen mode: ICoreWebView2_19 MemoryUsageTargetLevel LOW (remembered until the controller exists).
    void setMemoryTargetLow(bool low);
    bool memoryTargetLow() const { return m_lowMemory; }
    void trySuspend();
    void resume();

    void setPageVisible(bool visible);
    void focusPage();
    void refreshSiteStyles();        // re-register + live-apply SiteStore CSS

    int blockedCount() const { return m_blocked; }

    // JPEG snapshot of the page (ICoreWebView2::CapturePreview); null pixmap on failure.
    void capturePreview(std::function<void(const QPixmap&)> done);
    int activeDownloads() const { return m_activeDownloads; }
    // Cancel a download started by any view (id from downloadStarted). False when it is unknown or already done.
    static bool cancelDownload(const QString& id);
    static bool pauseDownload(const QString& id);
    static bool resumeDownload(const QString& id);

    // Chrome Web Store compatibility: on chromewebstore.google.com the view presents a plain desktop Chrome
    // User-Agent (no "Edg/") so the store enables "Add to Chrome"; everywhere else the runtime's own UA is used,
    // so Google sign-in and every other site see the real browser.
    static QString chromeUserAgent();

    // Rounds the native child window's corners (the page sits in a 10px-radius card).
    void setCornerRadius(int px, bool roundTop = true) { m_radius = px; m_roundTop = roundTop; applyRegion(); }

    // Browser-level profile helpers (ICoreWebView2Profile)
    void clearCache(std::function<void(bool)> done = {});
    void addExtension(const QString& folder, std::function<void(bool, QString)> done);
    // Same, reporting the id WebView2 assigned (ok=false: nameOrError holds the reason).
    void installExtension(const QString& folder, std::function<void(bool ok, QString id, QString nameOrError)> done);
    struct ExtensionInfo { QString id, name; bool enabled = true; };
    // Extensions installed in this tab's profile (ICoreWebView2Profile7). ok=false: runtime too old.
    void listExtensions(std::function<void(bool ok, QList<ExtensionInfo>)> done);
    void setExtensionEnabled(const QString& id, bool on, std::function<void(bool)> done = {});
    void removeExtension(const QString& id, std::function<void(bool)> done = {});

    // Global shortcut router: WebView2 swallows keys while focused, so every
    // view forwards key chords here first (set once by MainWindow).
    static std::function<bool(const QKeySequence&)> s_acceleratorHandler;
    static inline std::function<void()> s_ctrlPressed;   // a bare Ctrl went down inside a page (starts the Ctrl-hold badges)
    static inline bool s_keyRepeat = false;   // true while s_acceleratorHandler runs for an auto-repeated key
    // Optional per-view handler checked before the global one (Peek panel).
    void setAcceleratorOverride(std::function<bool(const QKeySequence&)> fn) { m_accelOverride = std::move(fn); }

    // ---- Pre-warmed pool: one hidden, fully initialised controller (white background, nothing loaded) waits per
    // window so the next tab that needs a page skips controller creation. takeWarm() hands it over (or nullptr);
    // warmSoon() refills the pool a moment later, off the critical path.
    static WebView* takeWarm(const QString& profileId);
    static void warmSoon(const QString& profileId, int delayMs = 1200);
    static inline bool s_poolEnabled = true;     // off in Zen / Minimalistic RAM mode
    static inline int s_pageRadius = 9;           // a tab's page inside the rounded page card (0 edge-to-edge)
    static inline int s_filterModeOverride = -1; // tests: 0 none, 1 ad networks only, 2 every request; -1 = settings
    static void dropWarm();

    ICoreWebView2* core() const { return m_core.get(); }
    ICoreWebView2Controller* controller() const { return m_controller.get(); }

signals:
    void ready();
    void urlChanged(const QUrl& url);
    void titleChanged(const QString& title);
    void iconChanged(const QIcon& icon);
    void loadingChanged(bool loading);
    void navigationCompleted(bool ok);
    void historyChanged(bool canBack, bool canForward);
    void audioChanged(bool playing, bool muted);
    void zoomChanged(double factor);
    void newWindowRequested(const QUrl& url, com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args);
    void webMessage(const QJsonObject& msg);
    void fullscreenChanged(bool fullscreen);
    void closeRequested();
    void blockedCountChanged(int count);
    void suspendedChanged(bool suspended);
    void pageFocused();
    void statusTextChanged(const QString& text);
    void extensionInstallRequested(const QString& extensionId);   // a .crx download / store "Add to Chrome" click
    void notificationBlocked();                     // a site asked to show notifications and was denied   // hovered link URL (empty = hide)
    // Downloads (shown in the floating Downloads pill instead of Edge's default bubble)
    void downloadStarted(const QString& id, const QString& fileName, qint64 totalBytes, const QString& sourceUrl);
    void downloadProgress(const QString& id, qint64 received, qint64 total);
    void downloadFinished(const QString& id, bool ok, const QString& path);
    void downloadPaused(const QString& id, bool paused);

protected:
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;
    bool eventFilter(QObject* o, QEvent* e) override;
    QPaintEngine* paintEngine() const override { return nullptr; }

private:
    void create();
    void onControllerCreated(ICoreWebView2Controller* controller);
    void wireEvents();
    void updateBounds();
    void applyRegion();
    void fetchFavicon();
    void recover(bool browserProcessGone);   // ProcessFailed: rebuild the controller when the browser process died
    void showCrashCard(bool unresponsive);   // renderer gone / hung: a "This page crashed · Reload" card in place
    void applyUserAgentFor(const QUrl& url);
    void registerDocumentScripts();
    static QKeySequence keyFromVirtualKey(UINT vk);

    Options m_opts;
    com::ComPtr<ICoreWebView2Environment> m_env;
    com::ComPtr<ICoreWebView2Controller> m_controller;
    com::ComPtr<ICoreWebView2> m_core;

    QUrl m_url;
    QString m_title;
    QIcon m_icon;
    bool m_loading = false, m_canBack = false, m_canForward = false;
    bool m_muted = false, m_playing = false, m_suspended = false;
    bool m_visible = true;
    bool m_lowMemory = false;
    bool m_roundTop = true;   // false: only the bottom corners are rounded (a pane header sits on top)
    int m_radius = 0;   // >0 clips the native window with a region, which leaves unpainted corners
    int m_blocked = 0;
    int m_styleRevision = -1;
    QString m_styleScriptId;
    std::vector<std::function<void()>> m_pending; // actions queued until ready
    std::function<bool(const QKeySequence&)> m_accelOverride;
    QWidget* m_watchedWindow = nullptr;
    QTimer m_fitTimer;
    QTimer m_boundsTimer;             // trailing put_Bounds while a resize / sidebar animation is in flight
    qint64 m_lastBoundsAt = 0;
    QRect m_lastBounds;
    bool m_forceFit = false;
    int m_activeDownloads = 0;
    QUrl m_crashedUrl;               // set while the crash card is shown: the URL "Reload" brings back
    QString m_defaultUA;             // the runtime's own User-Agent, restored when leaving the Web Store
    bool m_storeUA = false;
    QStringList m_extraScripts;
};

} // namespace sb

Q_DECLARE_METATYPE(sb::com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs>)
