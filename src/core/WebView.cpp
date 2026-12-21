#include "core/WebView.h"
#include <QTimer>
#include <QDateTime>
#include <QApplication>
#include <QUuid>
#include <QFileInfo>
#include "core/Engine.h"
#include "core/AdBlocker.h"
#include "features/SiteStore.h"
#include "features/FaviconCache.h"
#include "features/CleanUrl.h"
#include "features/ZoomPrefs.h"
#include "features/CrxInstaller.h"
#include "storage/Database.h"
#include <QFile>
#include <QPointer>
#include <QPixmap>
#include <QJsonDocument>
#include <QResizeEvent>
#include <QWindow>
#include <QGuiApplication>
#include <QStyleHints>
#include <QDebug>

namespace sb {

using namespace com;

std::function<bool(const QKeySequence&)> WebView::s_acceleratorHandler;

static QString loadResource(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

WebView::WebView(Options opts, QWidget* parent) : QWidget(parent), m_opts(std::move(opts)) {
    setAttribute(Qt::WA_NativeWindow);
    setAttribute(Qt::WA_NoSystemBackground);
    setAttribute(Qt::WA_PaintOnScreen);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(80, 60);
    m_url = m_opts.initialUrl;
    // Auto-Fit: re-evaluate the zoom once a resize settles (never per pixel of a drag).
    m_fitTimer.setSingleShot(true);
    m_fitTimer.setInterval(140);
    connect(&m_fitTimer, &QTimer::timeout, this, [this] { applyZoomPolicy(); });
    connect(ZoomPrefs::instance(), &ZoomPrefs::changed, this, [this](const QString& host) {
        if (host == pageHost()) applyZoomPolicy();
    });
    m_boundsTimer.setSingleShot(true);
    connect(&m_boundsTimer, &QTimer::timeout, this, [this] { m_lastBoundsAt = 0; updateBounds(); });
    create();
}

// ---------------------------------------------------------------- warm pool
namespace {
QPointer<WebView> g_warm;
QString g_warmProfile;
QWidget* warmHolder() {
    // A never-shown native top-level that parents the waiting WebView's HWND.
    static QPointer<QWidget> holder;
    if (!holder) {
        holder = new QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint);
        holder->setAttribute(Qt::WA_DontShowOnScreen);
        holder->resize(800, 600);
        (void)holder->winId();
    }
    return holder;
}
} // namespace

WebView* WebView::takeWarm(const QString& profileId) {
    if (!g_warm || g_warmProfile != profileId) return nullptr;
    WebView* v = g_warm;
    g_warm = nullptr;
    return v;
}

void WebView::dropWarm() {
    if (g_warm) g_warm->deleteLater();
    g_warm = nullptr;
}

void WebView::warmSoon(const QString& profileId, int delayMs) {
    if (!s_poolEnabled || profileId.isEmpty()) return;
    QTimer::singleShot(delayMs, qApp, [profileId] {
        if (!s_poolEnabled) return;
        if (g_warm && g_warmProfile == profileId) return;
        dropWarm();
        Options o;
        o.profileId = profileId;
        g_warmProfile = profileId;
        g_warm = new WebView(std::move(o), warmHolder());
        g_warm->resize(800, 600);
    });
}

WebView::~WebView() {
    if (m_watchedWindow) m_watchedWindow->removeEventFilter(this);
    if (m_controller) m_controller->Close();
}

void WebView::create() {
    (void)winId(); // force the native HWND now
    QPointer<WebView> self(this);
    Engine::instance()->withEnvironment(m_opts.profileId, [self](ICoreWebView2Environment* env) {
        if (!self) return;
        self->m_env = ComPtr<ICoreWebView2Environment>(env);
        const HWND hwnd = reinterpret_cast<HWND>(self->winId());
        auto handler = cb<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
            [self](HRESULT hr, ICoreWebView2Controller* ctl) -> HRESULT {
                if (FAILED(hr) || !ctl) {
                    qWarning() << "CreateCoreWebView2Controller failed" << Qt::hex << hr;
                    return S_OK;
                }
                if (!self) { ctl->Close(); return S_OK; }
                self->onControllerCreated(ctl);
                return S_OK;
            });
        // InPrivate (ephemeral, in-memory) controllers need Environment10.
        if (auto env10 = self->m_env.as<ICoreWebView2Environment10>()) {
            ComPtr<ICoreWebView2ControllerOptions> copts;
            if (SUCCEEDED(env10->CreateCoreWebView2ControllerOptions(copts.put())) && copts) {
                copts->put_IsInPrivateModeEnabled(self->m_opts.inPrivate ? TRUE : FALSE);
                env10->CreateCoreWebView2ControllerWithOptions(hwnd, copts.get(), handler.get());
                return;
            }
        }
        if (self->m_opts.inPrivate) qWarning() << "WebView2 runtime too old for InPrivate controllers";
        env->CreateCoreWebView2Controller(hwnd, handler.get());
    });
}

void WebView::onControllerCreated(ICoreWebView2Controller* ctl) {
    m_controller = ComPtr<ICoreWebView2Controller>(ctl);
    m_controller->get_CoreWebView2(m_core.put());

    // Match the window background so there's no white flash in dark mode.
    if (auto c2 = m_controller.as<ICoreWebView2Controller2>()) {
        const bool dark = QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
        COREWEBVIEW2_COLOR bg = dark ? COREWEBVIEW2_COLOR{255, 28, 28, 31} : COREWEBVIEW2_COLOR{255, 255, 255, 255};
        c2->put_DefaultBackgroundColor(bg);
    }

    ComPtr<ICoreWebView2Settings> settings;
    m_core->get_Settings(settings.put());
    if (settings) {
        // With ICoreWebView2_12 the hovered-link URL is drawn by the browser's own bottom-left pill (statusTextChanged);
        // older runtimes keep Edge's built-in status bubble.
        settings->put_IsStatusBarEnabled(m_core.as<ICoreWebView2_12>() ? FALSE : TRUE);
        settings->put_AreDevToolsEnabled(TRUE);
        // Zoom is owned by the browser shell (per-domain prefs + Auto-Fit): Ctrl+wheel / pinch arrive as
        // "zoom" web messages and Ctrl +/-/0 as accelerators, so Chromium's own per-origin zoom never fights it.
        settings->put_IsZoomControlEnabled(FALSE);
        settings->put_AreDefaultContextMenusEnabled(TRUE);
        settings->put_IsWebMessageEnabled(TRUE);
        if (auto s3 = settings.as<ICoreWebView2Settings3>()) s3->put_AreBrowserAcceleratorKeysEnabled(TRUE);
        if (auto s6 = settings.as<ICoreWebView2Settings6>()) s6->put_IsSwipeNavigationEnabled(TRUE);
    }

    wireEvents();
    registerDocumentScripts();
    if (m_lowMemory) setMemoryTargetLow(true);
    m_lastBounds = QRect();
    updateBounds();
    applyZoomPolicy();
    m_controller->put_IsVisible(isVisible() && m_visible ? TRUE : FALSE);

    if (m_opts.newWindowArgs) {
        // Adopt a window.open() target: must happen before any navigation.
        m_opts.newWindowArgs->put_NewWindow(m_core.get());
        m_opts.newWindowArgs->put_Handled(TRUE);
        if (m_opts.newWindowDeferral) m_opts.newWindowDeferral->Complete();
        m_opts.newWindowArgs.reset();
        m_opts.newWindowDeferral.reset();
    } else if (m_url.isValid() && !m_url.isEmpty()) {
        m_core->Navigate(w(m_url.toString(QUrl::FullyEncoded)).c_str());
    }

    auto pending = std::move(m_pending);
    m_pending.clear();
    for (auto& fn : pending) fn();
    emit ready();
}

void WebView::wireEvents() {
    QPointer<WebView> self(this);
    EventRegistrationToken tok{};

    m_core->add_SourceChanged(cb<ICoreWebView2SourceChangedEventHandler>(
        [self](ICoreWebView2* wv, ICoreWebView2SourceChangedEventArgs*) -> HRESULT {
            if (!self) return S_OK;
            LPWSTR uri = nullptr;
            wv->get_Source(&uri);
            const QString oldHost = self->pageHost();
            self->m_url = QUrl(take(uri));
            emit self->urlChanged(self->m_url);
            if (self->pageHost() != oldHost) { self->m_forceFit = false; self->applyZoomPolicy(); }
            return S_OK;
        }).get(), &tok);

    m_core->add_DocumentTitleChanged(cb<ICoreWebView2DocumentTitleChangedEventHandler>(
        [self](ICoreWebView2* wv, IUnknown*) -> HRESULT {
            if (!self) return S_OK;
            LPWSTR t = nullptr;
            wv->get_DocumentTitle(&t);
            self->m_title = take(t);
            emit self->titleChanged(self->m_title);
            return S_OK;
        }).get(), &tok);

    m_core->add_NavigationStarting(cb<ICoreWebView2NavigationStartingEventHandler>(
        [self](ICoreWebView2* wv, ICoreWebView2NavigationStartingEventArgs* args) -> HRESULT {
            if (!self) return S_OK;
            // Tracker stripping: utm_*, fbclid, gclid, mc_eid ... are removed before the request leaves.
            if (Database::setting("privacy.stripTrackers", true).toBool()) {
                LPWSTR uri = nullptr;
                args->get_Uri(&uri);
                const QUrl u(take(uri));
                if (hasTrackers(u)) {
                    args->put_Cancel(TRUE);
                    const std::wstring clean = w(stripTrackers(u).toString(QUrl::FullyEncoded));
                    ComPtr<ICoreWebView2> core(wv);
                    QTimer::singleShot(0, self.data(), [core, clean] { core->Navigate(clean.c_str()); });
                    return S_OK;
                }
            }
            self->m_loading = true;
            self->m_blocked = 0;
            emit self->blockedCountChanged(0);
            emit self->loadingChanged(true);
            return S_OK;
        }).get(), &tok);

    m_core->add_NavigationCompleted(cb<ICoreWebView2NavigationCompletedEventHandler>(
        [self](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT {
            if (!self) return S_OK;
            BOOL ok = FALSE;
            args->get_IsSuccess(&ok);
            self->m_loading = false;
            emit self->loadingChanged(false);
            emit self->navigationCompleted(ok);
            self->applyZoomPolicy();   // per-domain remembered zoom, else Auto-Fit
            return S_OK;
        }).get(), &tok);

    // Notification prompts: denied automatically unless the user turned that off (Settings › Privacy).
    m_core->add_PermissionRequested(cb<ICoreWebView2PermissionRequestedEventHandler>(
        [self](ICoreWebView2*, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
            if (!self) return S_OK;
            COREWEBVIEW2_PERMISSION_KIND kind = COREWEBVIEW2_PERMISSION_KIND_UNKNOWN_PERMISSION;
            args->get_PermissionKind(&kind);
            if (kind == COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS && Database::setting("privacy.blockNotifications", true).toBool()) {
                args->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                emit self->notificationBlocked();
            }
            return S_OK;
        }).get(), &tok);

    m_core->add_HistoryChanged(cb<ICoreWebView2HistoryChangedEventHandler>(
        [self](ICoreWebView2* wv, IUnknown*) -> HRESULT {
            if (!self) return S_OK;
            BOOL b = FALSE, f = FALSE;
            wv->get_CanGoBack(&b);
            wv->get_CanGoForward(&f);
            self->m_canBack = b; self->m_canForward = f;
            emit self->historyChanged(b, f);
            return S_OK;
        }).get(), &tok);

    // Crashed or hung renderer / dead browser process: recover quietly instead of leaving a grey page.
    m_core->add_ProcessFailed(cb<ICoreWebView2ProcessFailedEventHandler>(
        [self](ICoreWebView2*, ICoreWebView2ProcessFailedEventArgs* args) -> HRESULT {
            if (!self) return S_OK;
            COREWEBVIEW2_PROCESS_FAILED_KIND kind = COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED;
            args->get_ProcessFailedKind(&kind);
            const bool browserGone = kind == COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
            if (browserGone || kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED ||
                kind == COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE)
                QMetaObject::invokeMethod(self.data(), [self, browserGone] { if (self) self->recover(browserGone); }, Qt::QueuedConnection);
            return S_OK;
        }).get(), &tok);

    m_core->add_NewWindowRequested(cb<ICoreWebView2NewWindowRequestedEventHandler>(
        [self](ICoreWebView2*, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
            if (!self) return S_OK;
            LPWSTR uri = nullptr;
            args->get_Uri(&uri);
            // MainWindow decides: adopt as a tab (keeps opener) or plain new tab.
            emit self->newWindowRequested(QUrl(take(uri)), ComPtr<ICoreWebView2NewWindowRequestedEventArgs>(args));
            return S_OK;
        }).get(), &tok);

    m_core->add_WebMessageReceived(cb<ICoreWebView2WebMessageReceivedEventHandler>(
        [self](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT {
            if (!self) return S_OK;
            LPWSTR json = nullptr;
            if (SUCCEEDED(args->get_WebMessageAsJson(&json))) {
                const auto doc = QJsonDocument::fromJson(take(json).toUtf8());
                if (doc.isObject()) emit self->webMessage(doc.object());
            }
            return S_OK;
        }).get(), &tok);

    m_core->add_ContainsFullScreenElementChanged(cb<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
        [self](ICoreWebView2* wv, IUnknown*) -> HRESULT {
            if (!self) return S_OK;
            BOOL fs = FALSE;
            wv->get_ContainsFullScreenElement(&fs);
            emit self->fullscreenChanged(fs);
            return S_OK;
        }).get(), &tok);

    if (auto w12 = m_core.as<ICoreWebView2_12>()) {
        w12->add_StatusBarTextChanged(cb<ICoreWebView2StatusBarTextChangedEventHandler>(
            [self](ICoreWebView2* wv, IUnknown*) -> HRESULT {
                if (!self) return S_OK;
                auto w = ComPtr<ICoreWebView2>(wv).as<ICoreWebView2_12>();
                LPWSTR text = nullptr;
                if (w) w->get_StatusBarText(&text);
                emit self->statusTextChanged(text ? take(text) : QString());
                return S_OK;
            }).get(), &tok);
    }

    m_core->add_WindowCloseRequested(cb<ICoreWebView2WindowCloseRequestedEventHandler>(
        [self](ICoreWebView2*, IUnknown*) -> HRESULT {
            if (self) emit self->closeRequested();
            return S_OK;
        }).get(), &tok);

    // Downloads: take over Edge's default bubble so the browser can show its own pill.
    if (auto w4 = m_core.as<ICoreWebView2_4>()) {
        w4->add_DownloadStarting(cb<ICoreWebView2DownloadStartingEventHandler>(
            [self](ICoreWebView2*, ICoreWebView2DownloadStartingEventArgs* args) -> HRESULT {
                if (!self) return S_OK;
                ComPtr<ICoreWebView2DownloadOperation> op;
                args->get_DownloadOperation(op.put());
                LPWSTR path = nullptr;
                args->get_ResultFilePath(&path);
                const QString file = take(path);
                args->put_Handled(TRUE);                       // we draw the UI; the file still goes to Downloads
                if (!op) return S_OK;
                // Chrome extension: Chromium refuses .crx downloads from WebView2 ("Download interrupted"), so cancel
                // it and fetch the CRX3 ourselves from the Web Store update service by its id.
                QString uri;
                {
                    LPWSTR uriW = nullptr, mimeW = nullptr;
                    op->get_Uri(&uriW);
                    op->get_MimeType(&mimeW);
                    uri = take(uriW);
                    const QString mime = take(mimeW);
                    const bool crx = file.endsWith(".crx", Qt::CaseInsensitive) || mime == "application/x-chrome-extension"
                                     || uri.contains("/service/update2/crx") || uri.contains(".crx", Qt::CaseInsensitive);
                    if (crx) {
                        QString id = CrxInstaller::idFromStoreText(QUrl::fromPercentEncoding(uri.toUtf8()));
                        if (id.isEmpty()) id = CrxInstaller::idFromStoreText(self->m_url.toString());
                        if (!id.isEmpty()) {
                            args->put_Cancel(TRUE);
                            QTimer::singleShot(0, self, [self, id] { if (self) emit self->extensionInstallRequested(id); });
                            return S_OK;
                        }
                    }
                }
                INT64 total = 0;
                op->get_TotalBytesToReceive(&total);
                const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
                emit self->downloadStarted(id, QFileInfo(file).fileName(), qint64(total), uri);
                EventRegistrationToken t1{}, t2{};
                op->add_BytesReceivedChanged(cb<ICoreWebView2BytesReceivedChangedEventHandler>(
                    [self, id](ICoreWebView2DownloadOperation* o, IUnknown*) -> HRESULT {
                        if (!self) return S_OK;
                        INT64 got = 0, all = 0;
                        o->get_BytesReceived(&got);
                        o->get_TotalBytesToReceive(&all);
                        emit self->downloadProgress(id, qint64(got), qint64(all));
                        return S_OK;
                    }).get(), &t1);
                op->add_StateChanged(cb<ICoreWebView2StateChangedEventHandler>(
                    [self, id](ICoreWebView2DownloadOperation* o, IUnknown*) -> HRESULT {
                        if (!self) return S_OK;
                        COREWEBVIEW2_DOWNLOAD_STATE st = COREWEBVIEW2_DOWNLOAD_STATE_IN_PROGRESS;
                        o->get_State(&st);
                        if (st == COREWEBVIEW2_DOWNLOAD_STATE_IN_PROGRESS) return S_OK;
                        LPWSTR rp = nullptr;
                        o->get_ResultFilePath(&rp);
                        emit self->downloadFinished(id, st == COREWEBVIEW2_DOWNLOAD_STATE_COMPLETED, take(rp));
                        return S_OK;
                    }).get(), &t2);
                return S_OK;
            }).get(), &tok);
    }

    // Ad & tracker blocking at the network layer.
    m_core->AddWebResourceRequestedFilter(L"*", COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL);
    m_core->add_WebResourceRequested(cb<ICoreWebView2WebResourceRequestedEventHandler>(
        [self](ICoreWebView2*, ICoreWebView2WebResourceRequestedEventArgs* args) -> HRESULT {
            if (!self || !self->m_env) return S_OK;
            COREWEBVIEW2_WEB_RESOURCE_CONTEXT ctx;
            args->get_ResourceContext(&ctx);
            if (ctx == COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT) return S_OK; // never block navigations
            ComPtr<ICoreWebView2WebResourceRequest> req;
            args->get_Request(req.put());
            LPWSTR uri = nullptr;
            req->get_Uri(&uri);
            const QUrl u(take(uri));
            if (!AdBlocker::instance()->shouldBlock(u.host().toLower(), self->m_url.host().toLower())) return S_OK;
            ComPtr<ICoreWebView2WebResourceResponse> resp;
            self->m_env->CreateWebResourceResponse(nullptr, 403, L"Blocked", L"", resp.put());
            args->put_Response(resp.get());
            emit self->blockedCountChanged(++self->m_blocked);
            return S_OK;
        }).get(), &tok);

    // Zoom changes only come from applyZoomPolicy (built-in zoom keys are off); just report them.
    m_controller->add_ZoomFactorChanged(cb<ICoreWebView2ZoomFactorChangedEventHandler>(
        [self](ICoreWebView2Controller* c, IUnknown*) -> HRESULT {
            if (!self) return S_OK;
            double z = 1.0;
            c->get_ZoomFactor(&z);
            emit self->zoomChanged(z);
            return S_OK;
        }).get(), &tok);

    m_controller->add_GotFocus(cb<ICoreWebView2FocusChangedEventHandler>(
        [self](ICoreWebView2Controller*, IUnknown*) -> HRESULT {
            if (self) emit self->pageFocused();
            return S_OK;
        }).get(), &tok);

    // Route our shortcuts even while the page has keyboard focus.
    m_controller->add_AcceleratorKeyPressed(cb<ICoreWebView2AcceleratorKeyPressedEventHandler>(
        [self](ICoreWebView2Controller*, ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT {
            if (!self) return S_OK;
            COREWEBVIEW2_KEY_EVENT_KIND kind;
            args->get_KeyEventKind(&kind);
            if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN)
                return S_OK;
            UINT vk = 0;
            args->get_VirtualKey(&vk);
            const QKeySequence seq = keyFromVirtualKey(vk);
            if (seq.isEmpty()) return S_OK;
            COREWEBVIEW2_PHYSICAL_KEY_STATUS ks{};
            args->get_PhysicalKeyStatus(&ks);
            bool handled = false;
            if (self->m_accelOverride) handled = self->m_accelOverride(seq);
            s_keyRepeat = ks.WasKeyDown != FALSE;
            if (!handled && s_acceleratorHandler) handled = s_acceleratorHandler(seq);
            s_keyRepeat = false;
            if (handled) args->put_Handled(TRUE);
            return S_OK;
        }).get(), &tok);

    if (auto wv8 = m_core.as<ICoreWebView2_8>()) {
        auto audio = [self](ICoreWebView2*, IUnknown*) -> HRESULT {
            if (!self) return S_OK;
            auto w8 = self->m_core.as<ICoreWebView2_8>();
            BOOL playing = FALSE, muted = FALSE;
            w8->get_IsDocumentPlayingAudio(&playing);
            w8->get_IsMuted(&muted);
            self->m_playing = playing; self->m_muted = muted;
            emit self->audioChanged(playing, muted);
            return S_OK;
        };
        wv8->add_IsDocumentPlayingAudioChanged(cb<ICoreWebView2IsDocumentPlayingAudioChangedEventHandler>(audio).get(), &tok);
        wv8->add_IsMutedChanged(cb<ICoreWebView2IsMutedChangedEventHandler>(audio).get(), &tok);
    }

    if (auto wv15 = m_core.as<ICoreWebView2_15>()) {
        wv15->add_FaviconChanged(cb<ICoreWebView2FaviconChangedEventHandler>(
            [self](ICoreWebView2*, IUnknown*) -> HRESULT {
                if (self) self->fetchFavicon();
                return S_OK;
            }).get(), &tok);
    }
}

void WebView::recover(bool browserGone) {
    if (!m_core) return;
    if (!browserGone) {                      // renderer died: a plain reload spawns a fresh one
        QTimer::singleShot(250, this, [this] { if (m_core) m_core->Reload(); });
        return;
    }
    // The whole browser process is gone, so the controller is dead: tear it down and build a new one on the same URL.
    const QUrl keep = m_url;
    if (m_controller) m_controller->Close();
    m_controller.reset();
    m_core.reset();
    m_env.reset();
    m_opts.initialUrl = keep;
    m_opts.newWindowArgs.reset();
    m_opts.newWindowDeferral.reset();
    m_url = keep;
    create();
}

void WebView::fetchFavicon() {
    auto wv15 = m_core.as<ICoreWebView2_15>();
    if (!wv15) return;
    QPointer<WebView> self(this);
    wv15->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG, cb<ICoreWebView2GetFaviconCompletedHandler>(
        [self](HRESULT hr, IStream* stream) -> HRESULT {
            if (!self || FAILED(hr) || !stream) return S_OK;
            QByteArray data;
            char buf[8192];
            ULONG read = 0;
            while (SUCCEEDED(stream->Read(buf, sizeof buf, &read)) && read > 0) data.append(buf, int(read));
            QPixmap pm;
            if (!data.isEmpty() && pm.loadFromData(data)) {
                self->m_icon = QIcon(pm);
                FaviconCache::instance()->store(self->m_url, self->m_icon);   // keeps pins / history icons fresh after the tab closes
                emit self->iconChanged(self->m_icon);
            }
            return S_OK;
        }).get());
}

void WebView::registerDocumentScripts() {
    static const QString boot = loadResource(":/js/bootstrap.js");
    m_core->AddScriptToExecuteOnDocumentCreated(w(boot).c_str(), nullptr);
    refreshSiteStyles();
}

void WebView::refreshSiteStyles() {
    if (!m_core) return;
    auto* store = SiteStore::instance();
    if (store->revision() == m_styleRevision) return;
    m_styleRevision = store->revision();
    const QString script = store->styleScript();
    if (!m_styleScriptId.isEmpty()) m_core->RemoveScriptToExecuteOnDocumentCreated(w(m_styleScriptId).c_str());
    m_styleScriptId.clear();
    QPointer<WebView> self(this);
    m_core->AddScriptToExecuteOnDocumentCreated(w(script).c_str(),
        cb<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>(
            [self](HRESULT hr, LPCWSTR id) -> HRESULT {
                if (self && SUCCEEDED(hr)) self->m_styleScriptId = str(id);
                return S_OK;
            }).get());
    m_core->ExecuteScript(w(script).c_str(), nullptr); // apply to the live page too
}

// ------------------------------------------------------------------ actions
void WebView::navigate(const QUrl& url) {
    m_url = url;
    if (!m_core) return; // initial navigation happens in onControllerCreated
    m_core->Navigate(w(url.toString(QUrl::FullyEncoded)).c_str());
}

void WebView::navigateToString(const QString& html) {
    if (!m_core) { m_pending.push_back([this, html] { navigateToString(html); }); return; }
    m_core->NavigateToString(w(html).c_str());
}

QString WebView::pageHost() const { return SiteStore::hostKey(m_url); }

void WebView::goBack() { if (m_core) m_core->GoBack(); }
void WebView::goForward() { if (m_core) m_core->GoForward(); }
void WebView::reload() { if (m_core) m_core->Reload(); }
void WebView::stop() { if (m_core) m_core->Stop(); }

double WebView::zoom() const {
    double z = 1.0;
    if (m_controller) m_controller->get_ZoomFactor(&z);
    return z;
}

void WebView::setZoom(double factor) { setManualZoom(factor); }

// A zoom the user picked: remembered for this domain (zoom_prefs.json) and applied to every tab on it.
void WebView::setManualZoom(double factor) {
    m_forceFit = false;
    const QString host = pageHost();
    if (!host.isEmpty()) ZoomPrefs::instance()->set(host, factor);   // changed() -> applyZoomPolicy on matching views
    applyZoomPolicy(host.isEmpty() ? factor : -1.0);
}

// "Fit" in the zoom popover: forget the domain's manual zoom and fit the page to this pane's width,
// even when Auto-Fit is switched off globally.
void WebView::fitToWidth() {
    m_forceFit = true;
    const QString host = pageHost();
    if (ZoomPrefs::instance()->has(host)) ZoomPrefs::instance()->clear(host);
    applyZoomPolicy();
}

double WebView::targetZoom() const {
    const QString host = pageHost();
    if (ZoomPrefs::instance()->has(host)) return ZoomPrefs::instance()->get(host);
    if (m_forceFit || ZoomPrefs::autoFitEnabled()) return ZoomPrefs::fitFactor(width());
    return 1.0;
}

bool WebView::zoomIsAutoFit() const {
    return !ZoomPrefs::instance()->has(pageHost()) && (m_forceFit || ZoomPrefs::autoFitEnabled());
}

void WebView::applyZoomPolicy(double explicitFactor) {
    if (!m_controller) return;
    const double z = explicitFactor > 0 ? explicitFactor : targetZoom();
    double cur = 1.0;
    m_controller->get_ZoomFactor(&cur);
    if (std::abs(cur - z) > 0.004) m_controller->put_ZoomFactor(z);
}

void WebView::executeScript(const QString& js, JsonCallback done) {
    if (!m_core) { m_pending.push_back([this, js, done] { executeScript(js, done); }); return; }
    if (!done) { m_core->ExecuteScript(w(js).c_str(), nullptr); return; }
    m_core->ExecuteScript(w(js).c_str(), cb<ICoreWebView2ExecuteScriptCompletedHandler>(
        [done](HRESULT hr, LPCWSTR json) -> HRESULT {
            done(SUCCEEDED(hr) ? str(json) : QString());
            return S_OK;
        }).get());
}

void WebView::callDevTools(const QString& method, const QJsonObject& params, JsonCallback done) {
    if (!m_core) { if (done) done({}); return; }
    const QString p = QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact));
    m_core->CallDevToolsProtocolMethod(w(method).c_str(), w(p).c_str(),
        cb<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
            [done](HRESULT hr, LPCWSTR json) -> HRESULT {
                if (done) done(SUCCEEDED(hr) ? str(json) : QString());
                return S_OK;
            }).get());
}

void WebView::openDevTools() { if (m_core) m_core->OpenDevToolsWindow(); }

void WebView::setMuted(bool muted) {
    if (auto w8 = m_core.as<ICoreWebView2_8>()) w8->put_IsMuted(muted ? TRUE : FALSE);
}

void WebView::trySuspend() {
    auto w3 = m_core.as<ICoreWebView2_3>();
    if (!w3 || m_suspended || m_playing) return;
    m_controller->put_IsVisible(FALSE); // TrySuspend requires an invisible view
    QPointer<WebView> self(this);
    w3->TrySuspend(cb<ICoreWebView2TrySuspendCompletedHandler>(
        [self](HRESULT hr, BOOL ok) -> HRESULT {
            if (self && SUCCEEDED(hr) && ok) {
                self->m_suspended = true;
                emit self->suspendedChanged(true);
            }
            return S_OK;
        }).get());
}

void WebView::setMemoryTargetLow(bool low) {
    m_lowMemory = low;
    if (auto w19 = m_core.as<ICoreWebView2_19>())
        w19->put_MemoryUsageTargetLevel(low ? COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW : COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL);
}

void WebView::resume() {
    if (!m_suspended) return;
    if (auto w3 = m_core.as<ICoreWebView2_3>()) w3->Resume();
    m_suspended = false;
    emit suspendedChanged(false);
}

void WebView::setPageVisible(bool visible) {
    m_visible = visible;
    if (visible) resume();
    if (m_controller) m_controller->put_IsVisible(visible && isVisible() ? TRUE : FALSE);
}

void WebView::focusPage() {
    if (m_controller) m_controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}

void WebView::clearCache(std::function<void(bool)> done) {
    auto w13 = m_core.as<ICoreWebView2_13>();
    ComPtr<ICoreWebView2Profile> profile;
    if (w13) w13->get_Profile(profile.put());
    auto p2 = profile.as<ICoreWebView2Profile2>();
    if (!p2) { if (done) done(false); return; }
    p2->ClearBrowsingData(static_cast<COREWEBVIEW2_BROWSING_DATA_KINDS>(
                              COREWEBVIEW2_BROWSING_DATA_KINDS_DISK_CACHE | COREWEBVIEW2_BROWSING_DATA_KINDS_CACHE_STORAGE),
        cb<ICoreWebView2ClearBrowsingDataCompletedHandler>([done](HRESULT hr) -> HRESULT {
            if (done) done(SUCCEEDED(hr));
            return S_OK;
        }).get());
}

void WebView::addExtension(const QString& folder, std::function<void(bool, QString)> done) {
    auto w13 = m_core.as<ICoreWebView2_13>();
    ComPtr<ICoreWebView2Profile> profile;
    if (w13) w13->get_Profile(profile.put());
    auto p7 = profile.as<ICoreWebView2Profile7>();
    if (!p7) { done(false, tr("This WebView2 runtime does not support extensions.")); return; }
    p7->AddBrowserExtension(w(folder).c_str(), cb<ICoreWebView2ProfileAddBrowserExtensionCompletedHandler>(
        [done](HRESULT hr, ICoreWebView2BrowserExtension* ext) -> HRESULT {
            QString name;
            if (ext) { LPWSTR n = nullptr; ext->get_Name(&n); name = take(n); }
            done(SUCCEEDED(hr), name);
            return S_OK;
        }).get());
}

void WebView::listExtensions(std::function<void(bool, QList<ExtensionInfo>)> done) {
    auto w13 = m_core.as<ICoreWebView2_13>();
    ComPtr<ICoreWebView2Profile> profile;
    if (w13) w13->get_Profile(profile.put());
    auto p7 = profile.as<ICoreWebView2Profile7>();
    if (!p7) { done(false, {}); return; }
    p7->GetBrowserExtensions(cb<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler>(
        [done](HRESULT hr, ICoreWebView2BrowserExtensionList* list) -> HRESULT {
            QList<ExtensionInfo> out;
            UINT n = 0;
            if (SUCCEEDED(hr) && list) list->get_Count(&n);
            for (UINT i = 0; i < n; ++i) {
                ComPtr<ICoreWebView2BrowserExtension> e;
                if (FAILED(list->GetValueAtIndex(i, e.put())) || !e) continue;
                ExtensionInfo info;
                LPWSTR s = nullptr;
                if (SUCCEEDED(e->get_Id(&s))) info.id = take(s);
                s = nullptr;
                if (SUCCEEDED(e->get_Name(&s))) info.name = take(s);
                BOOL en = TRUE;
                e->get_IsEnabled(&en);
                info.enabled = en;
                out << info;
            }
            done(SUCCEEDED(hr), out);
            return S_OK;
        }).get());
}

// Finds the extension by id in this profile, then runs `act` on it.
static void withExtension(WebView* v, const QString& id, std::function<void(ICoreWebView2BrowserExtension*)> act,
                          std::function<void(bool)> fail, ComPtr<ICoreWebView2> core) {
    Q_UNUSED(v);
    auto w13 = core.as<ICoreWebView2_13>();
    ComPtr<ICoreWebView2Profile> profile;
    if (w13) w13->get_Profile(profile.put());
    auto p7 = profile.as<ICoreWebView2Profile7>();
    if (!p7) { if (fail) fail(false); return; }
    p7->GetBrowserExtensions(cb<ICoreWebView2ProfileGetBrowserExtensionsCompletedHandler>(
        [id, act, fail](HRESULT hr, ICoreWebView2BrowserExtensionList* list) -> HRESULT {
            UINT n = 0;
            if (SUCCEEDED(hr) && list) list->get_Count(&n);
            for (UINT i = 0; i < n; ++i) {
                ComPtr<ICoreWebView2BrowserExtension> e;
                if (FAILED(list->GetValueAtIndex(i, e.put())) || !e) continue;
                LPWSTR s = nullptr;
                if (SUCCEEDED(e->get_Id(&s)) && take(s) == id) { act(e.get()); return S_OK; }
            }
            if (fail) fail(false);
            return S_OK;
        }).get());
}

void WebView::setExtensionEnabled(const QString& id, bool on, std::function<void(bool)> done) {
    withExtension(this, id, [on, done](ICoreWebView2BrowserExtension* e) {
        e->Enable(on ? TRUE : FALSE, cb<ICoreWebView2BrowserExtensionEnableCompletedHandler>([done](HRESULT hr) -> HRESULT {
            if (done) done(SUCCEEDED(hr));
            return S_OK;
        }).get());
    }, done, m_core);
}

void WebView::removeExtension(const QString& id, std::function<void(bool)> done) {
    withExtension(this, id, [done](ICoreWebView2BrowserExtension* e) {
        e->Remove(cb<ICoreWebView2BrowserExtensionRemoveCompletedHandler>([done](HRESULT hr) -> HRESULT {
            if (done) done(SUCCEEDED(hr));
            return S_OK;
        }).get());
    }, done, m_core);
}

// ------------------------------------------------------------------ geometry
void WebView::updateBounds() {
    if (!m_controller) return;
    const qreal dpr = devicePixelRatioF();
    const QRect phys(0, 0, int(width() * dpr + 0.5), int(height() * dpr + 0.5));
    if (phys == m_lastBounds) return;     // Qt sends several identical resizes per frame while dragging
    // 120 fps cap while a window edge drag or the 160 ms sidebar slide resizes the page every frame: the first change
    // goes out at once, bursts inside 8 ms collapse into one trailing put_Bounds, and the final size always lands.
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (m_lastBoundsAt && now - m_lastBoundsAt < 8) {
        if (!m_boundsTimer.isActive()) m_boundsTimer.start(int(8 - (now - m_lastBoundsAt)));
        return;
    }
    m_lastBoundsAt = now;
    m_lastBounds = phys;
    RECT r{0, 0, LONG(phys.width()), LONG(phys.height())};
    m_controller->put_Bounds(r);
}

void WebView::applyRegion() {
    if (!internalWinId()) return;
    const HWND h = reinterpret_cast<HWND>(winId());
    if (m_radius <= 0 || (window() && window()->isFullScreen()) || width() < 4 || height() < 4) {
        SetWindowRgn(h, nullptr, TRUE);
        return;
    }
    const qreal dpr = devicePixelRatioF();
    const int w = int(width() * dpr + 0.5), hh = int(height() * dpr + 0.5), d = int(m_radius * dpr * 2);
    if (HRGN rgn = CreateRoundRectRgn(0, 0, w + 1, hh + 1, d, d)) SetWindowRgn(h, rgn, TRUE); // system owns rgn
}

void WebView::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    updateBounds();
    if (m_radius > 0) applyRegion();
    if (e->oldSize().width() != e->size().width() && zoomIsAutoFit()) m_fitTimer.start();
}

void WebView::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    if (window() != m_watchedWindow) {
        if (m_watchedWindow) m_watchedWindow->removeEventFilter(this);
        m_watchedWindow = window();
        m_watchedWindow->installEventFilter(this);
    }
    applyRegion();
    if (m_controller && m_visible) {
        resume();
        m_controller->put_IsVisible(TRUE);
        updateBounds();
    }
}

void WebView::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    if (m_controller) m_controller->put_IsVisible(FALSE);
}

bool WebView::eventFilter(QObject* o, QEvent* e) {
    if (o == m_watchedWindow && m_controller) {
        if (e->type() == QEvent::Move) m_controller->NotifyParentWindowPositionChanged();
    }
    return QWidget::eventFilter(o, e);
}

QKeySequence WebView::keyFromVirtualKey(UINT vk) {
    int key = 0;
    if (vk >= 'A' && vk <= 'Z') key = Qt::Key_A + int(vk - 'A');
    else if (vk >= '0' && vk <= '9') key = Qt::Key_0 + int(vk - '0');
    else if (vk >= VK_F1 && vk <= VK_F12) key = Qt::Key_F1 + int(vk - VK_F1);
    else switch (vk) {
        case VK_OEM_PLUS: key = Qt::Key_Equal; break;
        case VK_ADD: key = Qt::Key_Plus; break;
        case VK_OEM_MINUS: case VK_SUBTRACT: key = Qt::Key_Minus; break;
        case VK_OEM_COMMA: key = Qt::Key_Comma; break;
        case VK_ESCAPE: key = Qt::Key_Escape; break;
        case VK_RETURN: key = Qt::Key_Return; break;
        case VK_TAB: key = Qt::Key_Tab; break;
        case VK_LEFT: key = Qt::Key_Left; break;
        case VK_RIGHT: key = Qt::Key_Right; break;
        case VK_NUMPAD0: key = Qt::Key_0; break;
        case VK_PRIOR: key = Qt::Key_PageUp; break;
        case VK_NEXT: key = Qt::Key_PageDown; break;
        default: return {};
    }
    Qt::KeyboardModifiers mods;
    if (GetKeyState(VK_CONTROL) & 0x8000) mods |= Qt::ControlModifier;
    if (GetKeyState(VK_SHIFT) & 0x8000) mods |= Qt::ShiftModifier;
    if (GetKeyState(VK_MENU) & 0x8000) mods |= Qt::AltModifier;
    // Plain letters/digits are for the page; only F-keys, Esc and chords are ours.
    const bool chord = mods & (Qt::ControlModifier | Qt::AltModifier);
    if (!chord && !(key >= Qt::Key_F1 && key <= Qt::Key_F12) && key != Qt::Key_Escape) return {};
    return QKeySequence(QKeyCombination(mods, Qt::Key(key)));
}

} // namespace sb
