#include "ui/MainWindow.h"
#include "app/UpdateManager.h"
#include "ui/redesign/SetupFlow.h"
#include "ui/ExtensionToolbar.h"
#include "ui/TabPreview.h"
#include "ui/ShortcutSheet.h"
#include "features/Extensions.h"
#include "ui/Controls.h"
#include "ui/FirefoxImportCard.h"
#include "ui/Popovers.h"
#include <QStyle>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QPropertyAnimation>
#ifdef _WIN32
#include <windows.h>
#include <windowsx.h>
#endif
#include "core/AdBlocker.h"
#include "core/WebView.h"
#include "features/Commands.h"
#include "features/FaviconCache.h"
#include "features/Importers.h"
#include "features/LiveFolderWorker.h"
#include "features/Reader.h"
#include "features/Search.h"
#include "features/SiteStore.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include "ui/BrowserTab.h"
#include "ui/Dialogs.h"
#include "ui/redesign/MediaController.h"
#include "ui/redesign/BookmarksPopover.h"
#include "perf/AdaptivePerformance.h"
#include "ui/FirefoxImportDialog.h"
#include "ui/OnboardingDialog.h"
#include "ui/Overlays.h"
#include "features/FirefoxImporter.h"
#include "ui/QuickSwitcher.h"
#include "ui/TabSwitcher.h"
#include "features/CrxInstaller.h"
#include "features/DefaultBrowser.h"
#include "core/Engine.h"
#include <QVariantAnimation>
#include <QPushButton>
#include "ui/SplitView.h"
#include "perf/FrameProbe.h"
#include <QStandardPaths>
#include "ui/Theme.h"
#include "ui/Flagship.h"
#include "features/CleanUrl.h"
#include "features/Vault.h"
#include "features/Updater.h"
#include "app/Edition.h"
#include <QPixmapCache>
#include <QSessionManager>
#include <QCryptographicHash>
#include <QProcess>
#include <QPlainTextEdit>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QLocale>
#include <QSignalBlocker>
#include <algorithm>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QSet>
#include <QElapsedTimer>
#include <QSettings>
#include <QThread>
#include <algorithm>
#include "ui/Modal.h"
#include "ui/StartPage.h"
#include "ui/CornerOverlay.h"
#include "ui/FavLayout.h"
#include "ui/AccountBar.h"
#include <QScreen>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QWindow>
#include <QVBoxLayout>

namespace sb {

namespace {
// Starts the Ctrl-hold poll when Ctrl goes down in a Qt widget (sidebar, address bar, dialogs).
class CtrlKeyWatcher : public QObject {
public:
    CtrlKeyWatcher(QObject* parent, std::function<void()> fn) : QObject(parent), m_fn(std::move(fn)) {}
    bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Control) m_fn();
        return false;
    }
private:
    std::function<void()> m_fn;
};
} // namespace


static QString jsStr(const QString& s) {
    const QByteArray a = QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(a.mid(1, a.size() - 2));
}

static QString resText(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

// Drop target shown over the page while a tab is dragged from the sidebar.
class SplitDropZone : public QWidget {
public:
    // left = true: the dropped tab goes into the left pane, false: the right one.
    std::function<void(const QString&, bool left)> onDrop;
    explicit SplitDropZone(QWidget* owner)
        : QWidget(owner->window(), Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAcceptDrops(true);
    }
protected:
    // Translucent preview of the two halves; the one under the cursor lights up with the accent.
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), QColor(15, 23, 42, 26));
        for (int side = 0; side < 2; ++side) {
            const bool left = side == 0;
            const QRect half(left ? 0 : width() / 2, 0, width() / 2, height());
            const bool hot = m_hot && m_left == left;
            QColor a = Theme::instance()->accent();
            a.setAlpha(hot ? 70 : 18);
            p.setBrush(a);
            p.setPen(QPen(hot ? Theme::instance()->accent() : QColor(255, 255, 255, 140), hot ? 2 : 1, hot ? Qt::SolidLine : Qt::DashLine));
            p.drawRoundedRect(QRectF(half).adjusted(10.5, 10.5, -10.5, -10.5), 12, 12);
            p.setPen(hot ? Qt::white : QColor(255, 255, 255, 200));
            p.setFont(Theme::instance()->headerFont(15, QFont::DemiBold));
            p.drawText(half, Qt::AlignCenter, left ? QObject::tr("Open on the left") : QObject::tr("Open on the right"));
        }
    }
    void dragEnterEvent(QDragEnterEvent* e) override {
        if (!e->mimeData()->hasFormat("application/x-sb-tab")) return;
        e->acceptProposedAction();
        m_hot = true;
        m_left = e->position().x() < width() / 2;
        update();
    }
    void dragMoveEvent(QDragMoveEvent* e) override {
        const bool left = e->position().x() < width() / 2;
        if (left != m_left) { m_left = left; update(); }
        e->acceptProposedAction();
    }
    void dragLeaveEvent(QDragLeaveEvent*) override { m_hot = false; update(); }
    void dropEvent(QDropEvent* e) override {
        const QString id = QString::fromUtf8(e->mimeData()->data("application/x-sb-tab"));
        const bool left = e->position().x() < width() / 2;
        e->acceptProposedAction();
        hide();
        if (onDrop) onDrop(id, left);
    }
private:
    bool m_hot = false;
    bool m_left = false;
};

// The window canvas: one fill (the Space-tinted stone or graphite) with a faint light from the top. Every chrome
// panel (sidebar, header, tab strip) is transparent over it, so a Space switch repaints and never re-styles.
// The Space's colour also glows faintly from the top-left corner, behind the sidebar, so each Space has its own light
// without colouring anything you read. A Space switch fades canvas and glow to the new colour in 220 ms.
void MainWindow::paintEvent(QPaintEvent* e) {
    QPainter p(this);
    auto* th = Theme::instance();
    const QColor c = m_canvasShown.isValid() ? m_canvasShown : th->canvas();
    p.fillRect(e->rect(), c);
    if (isFullScreen() || EditionManager::instance()->leanActive()) return;
    QColor glow = m_glowShown.isValid() ? m_glowShown : th->accent();
    glow.setAlpha(th->dark() ? 34 : 30);
    QRadialGradient g(QPointF(0, 0), std::max(420.0, width() * 0.55));
    g.setColorAt(0, glow);
    glow.setAlpha(0);
    g.setColorAt(1, glow);
    p.fillRect(e->rect(), g);
}

void MainWindow::fadeCanvas() {
    auto* th = Theme::instance();
    const QColor fromC = m_canvasShown.isValid() ? m_canvasShown : th->canvas();
    const QColor fromG = m_glowShown.isValid() ? m_glowShown : th->accent();
    const QColor toC = th->canvas();
    const QColor toG = th->tint().isValid() ? th->tint() : th->accent();
    if (!m_canvasAnim) {
        m_canvasAnim = new QVariantAnimation(this);
        m_canvasAnim->setEasingCurve(QEasingCurve::OutCubic);
    }
    m_canvasAnim->stop();
    m_canvasAnim->disconnect(this);
    m_canvasAnim->setDuration(th->motion(220));
    m_canvasAnim->setStartValue(0.0);
    m_canvasAnim->setEndValue(1.0);
    auto lerp = [](const QColor& a, const QColor& b, qreal t) {
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                                a.blueF() + (b.blueF() - a.blueF()) * t);
    };
    connect(m_canvasAnim, &QVariantAnimation::valueChanged, this, [=](const QVariant& v) {
        m_canvasShown = lerp(fromC, toC, v.toReal());
        m_glowShown = lerp(fromG, toG, v.toReal());
        update();
    });
    if (m_canvasAnim->duration() <= 0) { m_canvasShown = toC; m_glowShown = toG; update(); return; }
    m_canvasAnim->start();
}

// ======================================================================= ctor
MainWindow::MainWindow() {
    setWindowTitle("Atlas");
    setObjectName("Main");
    setAttribute(Qt::WA_OpaquePaintEvent);  // paintEvent fills every pixel: the canvas is painted once, here
    connect(Theme::instance(), &Theme::canvasChanged, this, &MainWindow::fadeCanvas);
    connect(Theme::instance(), &Theme::changed, this, [this] { m_canvasShown = QColor(); m_glowShown = Theme::instance()->tint(); update(); });
    m_glowShown = Theme::instance()->tint();
    setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
    setMinimumSize(760, 520);
    setFocusPolicy(Qt::NoFocus);          // no blue focus ring around the window after closing modals
    Scrim::autoTrackDialogs();            // slate backdrop behind every dialog (Settings, rename, import, ...)
    buildUi();
    registerCommands();
    WebView::s_acceleratorHandler = [this](const QKeySequence& k) { return routeShortcut(k); };
    // Extension calls use a live view of the profile when one is open (else a hidden service view).
    Extensions::instance()->viewProvider = [this](const QString& profileId) -> WebView* {
        if (WebView* v = activeView(); v && v->isReady() && v->profileId() == profileId && !v->isInPrivate()) return v;
        for (auto* t : m_tabs)
            if (t->view() && t->view()->isReady() && t->profileId() == profileId && !t->isPrivate()) return t->view();
        return nullptr;
    };
    ExtensionPopupHost::openUrlHandler = [this](const QUrl& u) { newTab(u, true); };
    g_closedTabsProvider = [this] {
        QList<OpenTabInfo> out;
        for (int i = int(m_closedUrls.size()) - 1; i >= 0 && out.size() < 10; --i) {
            const QString u = m_closedUrls[i].toString();
            out.push_back({QString(), m_closedTitles.value(u), u, QIcon()});
        }
        return out;
    };
    qApp->installEventFilter(this);

    m_rebuildTimer.setSingleShot(true);
    m_rebuildTimer.setInterval(16);
    connect(&m_rebuildTimer, &QTimer::timeout, this, &MainWindow::rebuildChrome);

    m_suspendTimer.start(60 * 1000);
    connect(&m_suspendTimer, &QTimer::timeout, this, &MainWindow::suspendTick);
    // Crash restore: snapshot the open tabs every 45s (and on close), so a crash or power loss loses little.
    m_sessionTimer.start(45 * 1000);
    connect(&m_sessionTimer, &QTimer::timeout, this, [this] { if (!m_restoring) saveSession(); });
    // Atomic session restore: every change to tabs, Spaces, pins, groups, splits or the sidebar state schedules one
    // transactional snapshot a moment later (rebuildChrome runs after each of them), so a crash loses nothing.
    m_saveSoon.setSingleShot(true);
    m_saveSoon.setInterval(1200);
    connect(&m_saveSoon, &QTimer::timeout, this, [this] { if (!m_restoring) saveSession(); });
    // Windows sign-out / shutdown ends the process without a close event: snapshot the tabs first.
    connect(qApp, &QGuiApplication::commitDataRequest, this, [this](QSessionManager&) { if (!m_restoring) saveSession(); },
            Qt::DirectConnection);
    // Hover previews: refresh the visible tab's snapshot every 20 s (cheap JPEG via CapturePreview).
    m_thumbTimer.setInterval(20 * 1000);
    connect(&m_thumbTimer, &QTimer::timeout, this, [this] {
        if (m_active && isActiveWindow() && !isMinimized()) m_active->captureThumbnail();
    });
    m_thumbTimer.start();
    m_topPreviewTimer.setSingleShot(true);
    m_topPreviewTimer.setInterval(350);
    connect(&m_topPreviewTimer, &QTimer::timeout, this, [this] {
        if (!m_topTabs || m_topPreviewIndex < 0 || m_topPreviewIndex >= m_topTabs->count() || !m_topTabs->underMouse()) return;
        BrowserTab* t = tabById(m_topTabs->tabData(m_topPreviewIndex).toString());
        if (!t) return;
        TabPreview::Data d;
        d.icon = t->icon().isNull() ? FaviconCache::instance()->icon(t->url()) : t->icon();
        d.title = t->title();
        d.url = t->url().toString();
        QStringList st;
        if (t == m_active) st << tr("Active tab");
        if (t->isPlayingAudio()) st << (t->view() && t->view()->isMuted() ? tr("Muted") : tr("Playing audio"));
        if (t->isSuspended() || (!t->view() && !t->isBlank())) st << tr("Sleeping · memory freed");
        d.state = st.join("  ·  ");
        d.thumb = t->thumbnail();
        const QRect r = m_topTabs->tabRect(m_topPreviewIndex);
        TabPreview::show(m_topTabs->mapToGlobal(QPoint(r.center().x(), r.bottom() + 6)), d, true);
    });
    // Memory figures (Zen badge, toolbar indicator) come from the Adaptive Performance sample, taken every 10 s
    // anyway; no separate process scan. One early sample so the toolbar shows a number soon after start.
    connect(AdaptivePerformance::instance(), &AdaptivePerformance::sampled, this, [this] { updateRamBadge(); });
    QTimer::singleShot(2500, this, [] { AdaptivePerformance::instance()->sampleNow(); });
    // Ctrl held 300 ms -> number badges. The 50 ms poll runs only while Ctrl is down: it starts when a Ctrl press
    // reaches a page (WebView2's accelerator event) or a Qt widget (key event), and stops itself on release.
    // (It used to run all the time: 20 wake-ups a second with nothing happening.)
    m_ctrlTimer.setInterval(50);
    connect(&m_ctrlTimer, &QTimer::timeout, this, &MainWindow::pollCtrl);
    WebView::s_ctrlPressed = [this] { if (!m_ctrlTimer.isActive()) m_ctrlTimer.start(); };
    qApp->installEventFilter(new CtrlKeyWatcher(this, [this] { if (!m_ctrlTimer.isActive()) m_ctrlTimer.start(); }));
    m_fsTimer.setInterval(80);
    connect(&m_fsTimer, &QTimer::timeout, this, &MainWindow::pollFullscreenPill);

    auto* ws = Workspace::instance();
    connect(ws, &Workspace::pinsChanged, this, &MainWindow::scheduleRebuild);
    connect(ws, &Workspace::groupsChanged, this, &MainWindow::scheduleRebuild);
    connect(ws, &Workspace::feedChanged, this, &MainWindow::scheduleRebuild);
    connect(ws, &Workspace::spacesChanged, this, [this] {
        // A space may have been deleted: drop its tabs.
        for (auto* t : QList<BrowserTab*>(m_tabs))
            if (Workspace::instance()->space(t->spaceId()).id.isEmpty()) closeTab(t);
        Theme::instance()->setAccent(Workspace::instance()->currentSpace().color);
        applyProfileTint();
        scheduleRebuild();
    });
    connect(ws, &Workspace::currentSpaceChanged, this, &MainWindow::switchSpace);
    connect(ws, &Workspace::pinRemoved, this, [this](const Pin& p) {      // Ctrl+Z restores an accidental unpin
        if (m_undoing) return;
        m_undo.push_back({1, {}, {}, p, QDateTime::currentMSecsSinceEpoch()});
        while (m_undo.size() > 30) m_undo.removeFirst();
    });
    connect(FaviconCache::instance(), &FaviconCache::updated, this, &MainWindow::scheduleRebuild);
    connect(SiteStore::instance(), &SiteStore::stylesChanged, this, [this] {
        for (auto* t : m_tabs) if (t->view()) t->view()->refreshSiteStyles();
    });
    connect(Theme::instance(), &Theme::changed, this, [this] {
        Theme::instance()->applyWindowEffects(this);
        scheduleRebuild();
    });

    m_feeds = new LiveFolderWorker(this);
    m_feeds->start();
    m_updater = new Updater(this);
    connect(m_updater, &Updater::updateAvailable, this, [this](const QString& sha, const QUrl& url) {
        m_updateUrl = url;
        m_sidebar->setUpdateAvailable(sha);
    });
    connect(m_sidebar, &Sidebar::updateClicked, this, [this] { if (m_updateUrl.isValid()) newTab(m_updateUrl, true); });
    // The redesign has its own update channel (UpdateManager, see initRedesign); the classic notifier stays idle.
    if (s_privateWindow) setWindowTitle(tr("Private — Atlas"));

    Theme::instance()->setAccent(ws->currentSpace().color);
    applyProfileTint();
    if (!s_ephemeral) restoreSession();
    setTopTabs(Database::setting("ui.topTabs", false).toBool());
    if (Database::setting("ui.sidebarMode", 0).toInt() == 2) setSidebarDrawer(true);
    m_rail = Database::setting("ui.sidebarRail", false).toBool();   // hidden; the old icon-strip mode is gone
    applyShellLayout();

    // Always start compact (like a small utility window), centred; the user can maximise or resize from there.
    resize(1040, 680);       // 1040x680 -> sidebar 229px, page card 798px wide (see sidebarWidthFor)
    if (QScreen* sc = QGuiApplication::primaryScreen()) move(sc->availableGeometry().center() - QPoint(width() / 2, height() / 2));
    Theme::instance()->applyWindowEffects(this);
    showCurrent();

    // First run: welcome card with one-click Firefox / Chrome import.
    if (!s_ephemeral && Database::setting("ui.mode").toString() == "zen") QTimer::singleShot(0, this, [this] { setZenMode(true); });
    // First run (and once for everyone coming from SearchBrowser): the 4-step Atlas welcome tour.
    // First-run setup runs from main() before this window exists (SetupFlow); nothing to open here.
    // Extensions: restore any enabled unpacked extension the profile is missing, then show their toolbar icons.
    if (!s_privateWindow)
        QTimer::singleShot(1800, this, [this] { if (m_extBar) m_extBar->setProfile(Workspace::instance()->currentSpace().profileId); });
    // Keep one WebView2 controller warm so the next page opens without controller start-up.
    if (!s_privateWindow && !EditionManager::instance()->leanActive())
        WebView::warmSoon(Workspace::instance()->currentSpace().profileId, 2500);
    initRedesign();
}

MainWindow::~MainWindow() {
    WebView::s_acceleratorHandler = nullptr;
    Extensions::instance()->viewProvider = nullptr;
    ExtensionPopupHost::openUrlHandler = nullptr;
    ExtensionPopupHost::closeAll();
    g_closedTabsProvider = nullptr;
}

void MainWindow::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ONE 34px header bar above everything. The page is a native WebView2 child HWND, so nothing may float over it:
    // caption buttons live in this bar, never on top of a site's own header.
    m_header = new QWidget(this);
    m_header->setObjectName("Header");
    m_header->setAttribute(Qt::WA_StyledBackground);
    m_header->setProperty("dragRegion", true);
    m_header->setFixedHeight(kHeaderH);
    m_header->setFocusPolicy(Qt::NoFocus);
    auto* hl = new QHBoxLayout(m_header);
    hl->setContentsMargins(8, 0, 0, 0);
    hl->setSpacing(4);
    auto hbtn = [this](Theme::Glyph g, const QString& tip) {
        auto* b = new QToolButton(m_header);
        b->setObjectName("Chrome");
        b->setIcon(Theme::instance()->glyph(g, 16));
        b->setIconSize({16, 16});
        b->setToolTip(tip);
        b->setAutoRaise(true);
        b->setFixedSize(28, 28);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty("glyph", int(g));
        return b;
    };
    auto* hToggle = hbtn(Theme::Sidebar, tr("Hide or show the sidebar (Ctrl+Alt+S)"));
    m_hBack = hbtn(Theme::Back, tr("Back (Alt+Left)"));
    m_hForward = hbtn(Theme::Forward, tr("Forward (Alt+Right)"));
    m_hReload = hbtn(Theme::Refresh, tr("Reload (F5)"));
    m_hBoosts = hbtn(Theme::Boost, tr("Site Boosts"));
    m_hBookmarks = hbtn(Theme::Bookmark, tr("Bookmarks (Ctrl+Shift+B)"));
    m_hBack->setToolTip(tr("Back (Alt+Left) · hold for history"));
    m_hForward->setToolTip(tr("Forward (Alt+Right) · hold for history"));
    for (auto* b : {hToggle, m_hBack, m_hForward, m_hReload, m_hBoosts, m_hBookmarks}) hl->addWidget(b);
    armHistoryHold(m_hBack, true);
    armHistoryHold(m_hForward, false);
    hl->addSpacing(6);
    m_omniSlotHeader = new QHBoxLayout;
    m_omniSlotHeader->setContentsMargins(0, 0, 0, 0);
    hl->addLayout(m_omniSlotHeader);
    hl->addStretch(1);                                   // blank middle = HTCAPTION drag zone (Aero Snap, double-click maximise)
    // Zen strip (28px): only a centred domain pill and the live RAM badge between the drag zones.
    m_zenCenter = new QWidget(m_header);
    m_zenCenter->setProperty("dragRegion", true);
    {
        auto* zl = new QHBoxLayout(m_zenCenter);
        zl->setContentsMargins(0, 0, 0, 0);
        zl->setSpacing(6);
        zl->addStretch(1);
        auto* th = Theme::instance();
        auto* zd = new PillButton(m_zenCenter);
        zd->setRadius(10);
        zd->setPadding(14);
        zd->setColors(QColor("#F3F4F6"), QColor("#E5E7EB"), QColor("#E5E7EB"), QColor("#374151"));
        zd->setMinimumWidth(160);
        m_zenDomain = zd;
        m_zenDomain->setObjectName("ZenDomain");
        m_zenDomain->setCursor(Qt::PointingHandCursor);
        m_zenDomain->setFocusPolicy(Qt::NoFocus);
        m_zenDomain->setFont(th->uiFont(12, QFont::Medium));
        m_zenDomain->setToolTip(tr("Search or type a URL (Ctrl+K)"));
        auto* rb = new PillButton(m_zenCenter);
        rb->setPadding(10);
        rb->setIconSize({12, 12});
        rb->setColors(QColor("#ECFDF5"), QColor("#D1FAE5"), QColor("#D1FAE5"), QColor("#047857"));
        m_ramBadge = rb;
        m_ramBadge->setObjectName("RamBadge");
        m_ramBadge->setCursor(Qt::PointingHandCursor);
        m_ramBadge->setFocusPolicy(Qt::NoFocus);
        m_ramBadge->setFont(th->uiFont(11, QFont::DemiBold));
        m_ramBadge->setIcon(th->glyph(Theme::Leaf, 12, QColor("#047857")));
        m_ramBadge->setToolTip(tr("Ultra-Low RAM Minimalistic Mode · click to return to Normal (Ctrl+Shift+M)"));
        zl->addWidget(m_zenDomain);
        zl->addWidget(m_ramBadge);
        zl->addStretch(1);
        connect(m_zenDomain, &QPushButton::clicked, this, [this] {
            m_palette->open(m_active && !m_active->url().isEmpty() ? m_active->url().toString() : QString());
        });
        connect(m_ramBadge, &QPushButton::clicked, this, [this] { setZenMode(false); });
    }
    m_zenCenter->hide();
    hl->addWidget(m_zenCenter, 100);
    m_headerMediaSlot = new QHBoxLayout;
    m_headerMediaSlot->setContentsMargins(0, 0, 0, 0);
    hl->addLayout(m_headerMediaSlot);
    m_hNewTab = hbtn(Theme::Add, tr("New Tab (Ctrl+T)"));
    connect(m_hNewTab, &QToolButton::clicked, this, [this] { newTab(); m_omnibox->focusAndSelect(); });
    m_hNewTab->hide();                                   // tabs-on-top only (refreshTopTabBar)
    hl->addWidget(m_hNewTab);
    auto* mp = new PillButton(Theme::instance()->glyph(Theme::Leaf, 14, QColor("#047857")), tr("Zen"), m_header);
    mp->setPadding(10);
    mp->setIconSize({14, 14});
    mp->setColors(QColor("#FFFFFF"), QColor("#F3F4F6"), QColor("#E5E7EB"), QColor("#374151"));
    mp->setFixedHeight(24);
    m_modePill = mp;
    m_modePill->setObjectName("ModePill");
    m_modePill->setCursor(Qt::PointingHandCursor);
    m_modePill->setFocusPolicy(Qt::NoFocus);
    m_modePill->setFont(Theme::instance()->uiFont(12, QFont::Medium));
    m_modePill->setToolTip(tr("Switch to Ultra-Low RAM Minimalistic Mode (Ctrl+Shift+M)"));
    connect(m_modePill, &QPushButton::clicked, this, [this] { setZenMode(!m_zen); });
    hl->addWidget(m_modePill);
    hl->addSpacing(4);
    QWidget* privateTag = nullptr;
    if (s_privateWindow) {
        auto* pt = new QLabel(tr("Private"), m_header);
        pt->setFont(Theme::instance()->uiFont(12, QFont::DemiBold));
        pt->setStyleSheet("QLabel{background:#111827;color:white;border-radius:11px;padding:2px 10px;}");
        hl->addWidget(pt);
        hl->addSpacing(4);
        privateTag = pt;
    }
    m_extBar = new ExtensionToolbar(m_header);           // one 28px icon per enabled extension, popups on click
    connect(m_extBar, &ExtensionToolbar::openUrl, this, [this](const QUrl& u) { newTab(u, true); });
    // Chrome's side panel has no WebView2 equivalent: the panel page opens in a peek window beside the page instead.
    connect(m_extBar, &ExtensionToolbar::openSidePanel, this, [this](const QUrl& u) {
        if (m_active && !m_active->isPrivate()) peek(m_active, u); else newTab(u, true);
    });
    hl->addWidget(m_extBar);
    m_hExt = hbtn(Theme::Puzzle, tr("Extensions (Ctrl+Shift+E)"));
    m_hDownloads = hbtn(Theme::Download, tr("Downloads"));
    m_hSplit = hbtn(Theme::Split, tr("Split View (Ctrl+Shift+V)"));
    hl->addWidget(m_hExt);
    hl->addWidget(m_hDownloads);
    hl->addWidget(m_hSplit);
    hl->addSpacing(6);
    auto* div = new QFrame(m_header);
    div->setObjectName("HeaderDivider");
    div->setFixedSize(1, 18);
    hl->addWidget(div);
    hl->addSpacing(4);
    m_winControls = new WindowControls(this, m_header);
    hl->addWidget(m_winControls);
    m_normalOnly = {hToggle, m_hBack, m_hForward, m_hReload, m_hBoosts, m_hBookmarks, m_modePill, m_extBar, m_hExt, m_hDownloads, m_hSplit, div};
    Q_UNUSED(privateTag);
    connect(hToggle, &QToolButton::clicked, this, [this] { toggleSidebarFold(); });
    connect(m_hBack, &QToolButton::clicked, this, [this] { if (auto* v = activeView()) v->goBack(); });
    connect(m_hForward, &QToolButton::clicked, this, [this] { if (auto* v = activeView()) v->goForward(); });
    connect(m_hReload, &QToolButton::clicked, this, [this] { if (auto* v = activeView()) v->reload(); });
    connect(m_hBoosts, &QToolButton::clicked, this, &MainWindow::openBoosts);
    connect(m_hBookmarks, &QToolButton::clicked, this, &MainWindow::toggleBookmarks);
    connect(m_hExt, &QToolButton::clicked, this, &MainWindow::toggleExtensions);
    connect(m_hDownloads, &QToolButton::clicked, this, &MainWindow::toggleDownloads);
    connect(m_hSplit, &QToolButton::clicked, this, [this] {
        auto* sv = m_active ? splitFor(m_active->spaceId()) : nullptr;
        if (sv && sv->contains(m_active)) unsplit(); else splitAdd();
    });
    connect(Theme::instance(), &Theme::changed, m_header, [this] {   // re-ink icons for the current theme
        for (auto* b : m_header->findChildren<QToolButton*>())
            if (b->property("glyph").isValid()) b->setIcon(Theme::instance()->glyph(Theme::Glyph(b->property("glyph").toInt()), 16));
    });
    root->addWidget(m_header);

    // ---- top bar (tabs-on-top layout)
    m_topBar = new QWidget(this);
    m_topBar->setObjectName("TopBar");
    m_topBar->setAttribute(Qt::WA_StyledBackground);
    auto* tb = new QVBoxLayout(m_topBar);
    tb->setContentsMargins(8, 4, 8, 0);   // right gap: the caption pill floats over the corner
    m_topBar->setProperty("dragRegion", true);
    tb->setSpacing(2);
    auto* row1 = new QHBoxLayout;
    auto mk = [this](Theme::Glyph g, const QString& tip, auto fn) {
        auto* b = new QToolButton(m_topBar);
        b->setObjectName("Chrome");
        b->setIcon(Theme::instance()->glyph(g, 16));
        b->setToolTip(tip);
        b->setFixedSize(28, 28);
        connect(b, &QToolButton::clicked, this, fn);
        return b;
    };
    row1->addWidget(mk(Theme::Back, tr("Back"), [this] { if (auto* v = activeView()) v->goBack(); }));
    row1->addWidget(mk(Theme::Forward, tr("Forward"), [this] { if (auto* v = activeView()) v->goForward(); }));
    row1->addWidget(mk(Theme::Refresh, tr("Reload"), [this] { if (auto* v = activeView()) v->reload(); }));
    m_topOmniSlot = new QHBoxLayout;
    row1->addLayout(m_topOmniSlot, 1);
    m_topMediaSlot = new QHBoxLayout;
    row1->addLayout(m_topMediaSlot);
    m_topSpaceBtn = new QToolButton(m_topBar);
    m_topSpaceBtn->setObjectName("Chrome");
    m_topSpaceBtn->setPopupMode(QToolButton::InstantPopup);
    m_topSpaceBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
    row1->addWidget(m_topSpaceBtn);
    row1->addWidget(mk(Theme::Settings, tr("Settings"), [this] { openSettings(); }));
    auto* row1w = new QWidget(m_topBar);   // superseded by the header bar; kept (hidden) so its slots stay valid
    row1w->setLayout(row1);
    row1w->hide();
    tb->addWidget(row1w);
    auto* row2 = new QHBoxLayout;
    row2->setSpacing(2);
    m_topPins = new QHBoxLayout;
    m_topPins->setSpacing(2);
    row2->addLayout(m_topPins);
    m_topTabs = new QTabBar(m_topBar);
    m_topTabs->setObjectName("TopTabs");
    m_topTabs->setTabsClosable(false);       // each tab gets Atlas's own close button (see rebuild), not Qt's default
    m_topTabs->setMovable(false);
    m_topTabs->setExpanding(false);
    m_topTabs->setDrawBase(false);
    m_topTabs->setElideMode(Qt::ElideRight);
    m_topTabs->setUsesScrollButtons(true);
    m_topTabs->setMouseTracking(true);       // hover previews (MainWindow::eventFilter)
    connect(m_topTabs, &QTabBar::tabBarClicked, this, [this](int i) {
        if (i >= 0) activateTab(tabById(m_topTabs->tabData(i).toString()));
    });
    connect(m_topTabs, &QTabBar::tabCloseRequested, this, [this](int i) { closeTab(tabById(m_topTabs->tabData(i).toString())); });
    m_topTabs->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_topTabs, &QTabBar::customContextMenuRequested, this, [this](const QPoint& p) {
        const int i = m_topTabs->tabAt(p);
        if (i >= 0) showTabMenu(tabById(m_topTabs->tabData(i).toString()), m_topTabs->mapToGlobal(p));
    });
    row2->addWidget(m_topTabs, 1);        // the "+" lives in the header, right beside the Zen pill
    tb->addLayout(row2);
    root->addWidget(m_topBar);

    // ---- sidebar + content
    m_central = new QWidget(this);
    m_central->setProperty("dragRegion", true);
    m_central->setFocusPolicy(Qt::NoFocus);
    m_hbox = new QHBoxLayout(m_central);
    m_hbox->setContentsMargins(0, 6, 6, 6);   // the page card floats 6px inside the chrome
    m_hbox->setSpacing(0);
    root->addWidget(m_central, 1);

    m_sidebar = new Sidebar(m_central);
    m_hbox->addWidget(m_sidebar);
    m_drawerTimer.setInterval(70);
    connect(&m_drawerTimer, &QTimer::timeout, this, &MainWindow::pollDrawer);
    m_customSidebar = Database::setting("ui.sidebarWidth", 0).toInt();   // 0 = automatic (22% of the window, 220-300px)
    applySidebarWidth();
    // Drag handle on the sidebar's right edge (200-380px).
    m_grip = new QWidget(m_central);
    m_grip->setFixedWidth(5);
    m_grip->setFocusPolicy(Qt::NoFocus);
    m_grip->setCursor(Qt::SizeHorCursor);
    m_grip->setToolTip(tr("Drag to resize · double-click for icons only"));
    m_grip->installEventFilter(this);
    m_hbox->addWidget(m_grip);

    m_contentFrame = new QWidget(m_central);
    m_contentFrame->setObjectName("ContentFrame");
    m_contentFrame->setAttribute(Qt::WA_StyledBackground);
    // Antialiased 12px white card with a #E5E7EB hairline; square and borderless edge-to-edge / fullscreen, bare in Split View.
    RoundedSurface::install(m_contentFrame, {
        [this] { return m_contentFrame->property("edge").toBool() ? 0.0 : 10.0; },
        [this] { return m_contentFrame->property("split").toBool() ? QColor(Qt::transparent) : Theme::instance()->surface(); },
        [this] {
            const bool bare = m_contentFrame->property("split").toBool() || m_contentFrame->property("edge").toBool();
            QColor h = Theme::instance()->hairline();
            if (!Theme::instance()->dark()) h = h.darker(104);
            return bare ? QColor() : h;
        }});
    auto* cf = new QVBoxLayout(m_contentFrame);
    cf->setContentsMargins(1, 1, 1, 1);
    m_stack = new QStackedWidget(m_contentFrame);
    cf->addWidget(m_stack);
    m_hbox->addWidget(m_contentFrame, 1);
    m_contentFrame->setFocusPolicy(Qt::NoFocus);
    connect(m_stack, &QStackedWidget::currentChanged, this, [this] {
        const bool split = qobject_cast<SplitView*>(m_stack->currentWidget()) != nullptr;
        if (m_contentFrame->property("split").toBool() == split) return;    // a tab switch: nothing to re-style
        m_contentFrame->setProperty("split", split);
        m_contentFrame->layout()->setContentsMargins(split ? 0 : 1, split ? 0 : 1, split ? 0 : 1, split ? 0 : 1);
        m_contentFrame->style()->unpolish(m_contentFrame);
        m_contentFrame->style()->polish(m_contentFrame);
        m_contentFrame->update();
    });

    auto* start = new StartPage(m_stack);      // shown when there is no tab at all (e.g. after closing the last one)
    m_empty = start;
    connect(start, &StartPage::navigate, this, [this](const QUrl& u) { newTab(u, true); });
    connect(start, &StartPage::action, this, [this](const QString& id) { runStartAction(id); });
    m_stack->addWidget(m_empty);

    // ---- omnibox, palette, media
    m_omnibox = new Omnibox(this);
    auto tabsProvider = [this] {
        QList<OpenTabInfo> out;
        for (auto* t : m_tabs) {
            const QString space = Workspace::instance()->space(t->spaceId()).name;
            out.push_back({t->id(), t->title() + (t->spaceId() == Workspace::instance()->currentSpaceId() ? QString() : "  ·  " + space),
                           t->url().toString(), t->icon()});
        }
        return out;
    };
    m_omnibox->setTabsProvider(tabsProvider);
    connect(m_omnibox, &Omnibox::entryActivated, this, &MainWindow::onQuickEntry);
    connect(m_omnibox, &Omnibox::boostClicked, this, &MainWindow::openBoosts);
    connect(m_omnibox, &Omnibox::readerClicked, this, &MainWindow::toggleReader);
    connect(m_omnibox, &Omnibox::paletteRequested, this, [this] {
        m_palette->open(m_active && !m_active->url().isEmpty() ? m_active->url().toString() : QString());
    });
    m_palette = new CommandPalette(this);
    m_palette->setTabsProvider(tabsProvider);
    connect(m_palette, &CommandPalette::entryActivated, this, &MainWindow::onQuickEntry);
    // Media: one toolbar button + popover (MediaController). Nothing is placed under the tabs or in the sidebar.
    m_mediaCtl = new MediaController(this);
    m_mediaCtl->windowRect = [this] { return QRect(mapToGlobal(QPoint(0, 0)), size()); };
    connect(m_mediaCtl, &MediaController::visibilityChanged, this, &MainWindow::relayoutHeader);
    connect(m_mediaCtl, &MediaController::jumpToTab, this, [this](BrowserTab* t) {
        if (t->spaceId() != Workspace::instance()->currentSpaceId()) Workspace::instance()->setCurrentSpace(t->spaceId());
        activateTab(t);
    });
    m_omnibox->setFixedWidth(340);                       // relayoutHeader() sizes it to the space left (200-480)
    m_omnibox->setPlaceholderText(tr("Search or type URL…  (Ctrl+K)"));
    m_omniSlotHeader->addWidget(m_omnibox);
    m_zoomPop = new ZoomPopover(this);
    connect(m_omnibox, &Omnibox::zoomPillClicked, this, [this] {          // one click on "75%": back to 100%
        if (m_zoomPop->isVisible()) m_zoomPop->hide();
        if (!activeView()) return;
        zoomStep(0, true);
        toast(tr("Zoom reset to 100%"));
    });
    connect(m_omnibox, &Omnibox::translateClicked, this, [this] { translatePage(false); });
    connect(m_omnibox, &Omnibox::keyClicked, this, [this] { offerFill(m_active); });
    connect(m_omnibox, &Omnibox::zoomMenuRequested, this, [this] {
        if (m_zoomPop->isVisible() || m_zoomPop->justClosed()) { m_zoomPop->hide(); return; }
        WebView* v = activeView();
        if (!v) return;
        m_zoomPop->openAt(m_omnibox->zoomPillGlobalRect(), v->zoom(), v->zoomIsAutoFit(), v->pageHost());
    });
    connect(m_zoomPop, &ZoomPopover::step, this, [this](int d) { zoomStep(d, true); });
    connect(m_zoomPop, &ZoomPopover::reset, this, [this] { zoomStep(0, true); });
    connect(m_zoomPop, &ZoomPopover::fit, this, [this] {
        if (WebView* v = activeView()) { v->fitToWidth(); updateZoomBadge(); }
    });
    m_normalOnly << m_omnibox;
    connect(m_omnibox, &Omnibox::copyCleanClicked, this, &MainWindow::copyCleanLink);
    connect(m_omnibox, &Omnibox::qrClicked, this, &MainWindow::showQr);
    connect(m_omnibox, &Omnibox::bookmarkClicked, this, &MainWindow::bookmarkCurrentPage);
    connect(Workspace::instance(), &Workspace::pinsChanged, this, [this] { updateBookmarkStar(); });
    m_headerMediaSlot->addWidget(m_mediaCtl->button(), 0, Qt::AlignVCenter);
    m_headerMediaSlot->setSpacing(0);
    m_sidebar->setHeaderMode(true);          // nav buttons live in the header now

    // No hover-title labels in the header: a QToolTip popping up under the sidebar toggle covered ← and →.
    // The text stays available to screen readers as the accessible name.
    for (QWidget* w : m_header->findChildren<QWidget*>()) {
        if (w->toolTip().isEmpty()) continue;
        if (w->accessibleName().isEmpty()) w->setAccessibleName(w->toolTip());
        w->setToolTip(QString());
    }

    // ---- toast
    m_toast = new QLabel(nullptr, Qt::ToolTip | Qt::FramelessWindowHint);
    m_toast->setAttribute(Qt::WA_ShowWithoutActivating);
    m_toast->setMargin(10);
    m_toastTimer.setSingleShot(true);
    connect(&m_toastTimer, &QTimer::timeout, m_toast, &QWidget::hide);

    // ---- sidebar signals
    auto* s = m_sidebar;
    connect(s, &Sidebar::back, this, [this] { if (auto* v = activeView()) v->goBack(); });
    connect(s, &Sidebar::forward, this, [this] { if (auto* v = activeView()) v->goForward(); });
    connect(s, &Sidebar::reload, this, [this] { if (auto* v = activeView()) v->reload(); });
    connect(s, &Sidebar::settings, this, &MainWindow::openSettings);
    connect(s, &Sidebar::openBookmarks, this, &MainWindow::toggleBookmarks);
    connect(s, &Sidebar::openLibraryPage, this, &MainWindow::openLibrary);
    connect(s, &Sidebar::boosts, this, &MainWindow::openBoosts);
    connect(s, &Sidebar::foldToggled, this, &MainWindow::toggleSidebarFold);
    connect(s, &Sidebar::newTab, this, [this] { newTab(); m_omnibox->focusAndSelect(); });
    connect(s, &Sidebar::commandBar, this, [this] { m_palette->open(); });
    connect(s, &Sidebar::openPin, this, &MainWindow::openPin);
    connect(s, &Sidebar::openFeedItem, this, [this](qint64 id, const QString& url) {
        Workspace::instance()->markFeedItemRead(id);
        openUrl(QUrl(url), true);
    });
    connect(s, &Sidebar::activateTab, this, [this](const QString& id) { activateTab(tabById(id)); });
    connect(s, &Sidebar::closeTab, this, [this](const QString& id) { closeTab(tabById(id)); });
    connect(s, &Sidebar::muteTab, this, [this](const QString& id) {
        if (auto* t = tabById(id); t && t->view()) {
            t->view()->setMuted(!t->view()->isMuted());
            toast(t->view()->isMuted() ? tr("Muted %1").arg(t->title()) : tr("Unmuted %1").arg(t->title()));
            scheduleRebuild();
        }
    });
    connect(s, &Sidebar::tabContextMenu, this, [this](const QString& id, const QPoint& p) { showTabMenu(tabById(id), p); });
    connect(s, &Sidebar::pinTab, this, [this](const QString& id, const QString& folder) {
        if (auto* t = tabById(id)) pinTab(t, folder);
    });
    connect(s, &Sidebar::moveTabToGroup, this, [this](const QString& id, const QString& group) {
        if (auto* t = tabById(id)) { t->setGroupId(group); scheduleRebuild(); }
    });
    connect(s, &Sidebar::switchSpace, this, [](const QString& id) { Workspace::instance()->setCurrentSpace(id); });
    connect(s, &Sidebar::newSpace, this, [this] {
        SpaceDialog d(QString(), this);
        if (d.exec() == QDialog::Accepted) Workspace::instance()->setCurrentSpace(d.resultSpaceId());
    });
    connect(s, &Sidebar::editSpace, this, [this](const QString& id) { SpaceDialog d(id, this); d.exec(); });
    connect(s, &Sidebar::refreshFeed, this, [this](const QString& id) { m_feeds->refresh(id); });
    connect(s, &Sidebar::openPinInSplit, this, [this](const QString& id) {
        const Pin p = Workspace::instance()->pin(id);
        if (p.id.isEmpty() || !m_active) { if (!p.id.isEmpty()) openPin(id, true); return; }
        auto* t = newTab(QUrl(p.url), false);
        t->setPinId(id);
        splitAdd(t);
    });
    connect(s, &Sidebar::favoriteToTab, this, [this](const QString& id) {
        const Pin p = Workspace::instance()->pin(id);
        if (p.id.isEmpty()) return;
        for (auto* t : currentTabs()) if (t->pinId() == id) t->setPinId({});
        Workspace::instance()->removePin(id);
        newTab(QUrl(p.url), true);
    });
    connect(s, &Sidebar::tabToFavorite, this, [this](const QString& id) { if (auto* t = tabById(id)) pinTab(t, QString(), true); });
    connect(s, &Sidebar::tabDragStarted, this, &MainWindow::showSplitDropZone);
    connect(s, &Sidebar::tabDragFinished, this, [this] { if (m_dropZone) m_dropZone->hide(); });
    connect(s, &Sidebar::bookmarksToggled, this, [this] { scheduleRebuild(); });
    connect(s, &Sidebar::renameTab, this, [this](const QString& id, const QString& title) {
        if (auto* t = tabById(id)) {
            t->setCustomTitle(title);
            if (!t->isPrivate() && !s_ephemeral) Database::setSetting("tabTitle." + id, title);
            if (t == m_active) setWindowTitle(t->title() + " — Atlas");
        }
    });
    connect(s, &Sidebar::scrollTopRequested, this, [this](const QString& id) {
        auto* t = tabById(id);
        WebView* v = t ? t->view() : nullptr;
        if (v) v->executeScript("window.scrollTo({top:0,behavior:'smooth'})");
    });
    connect(s, &Sidebar::tabDraggedOut, this, [this](const QString& id) {     // tear-off: the tab opens in a new window
        auto* t = tabById(id);
        if (!t || t->url().isEmpty()) return;
        openNewWindow({t->isPrivate() ? "--private" : "--window", t->url().toString(QUrl::FullyEncoded)});
        closeTab(t);
    });
}

// ============================================================== commands
void MainWindow::addCommand(const QString& id, const QString& title, const QStringList& aliases,
                            const QKeySequence& key, std::function<void(const QString&)> fn,
                            const QList<QKeySequence>& extraKeys) {
    QList<QKeySequence> keys;
    if (!key.isEmpty()) keys << key;
    keys += extraKeys;
    m_defaultKeys.insert(id, keys);
    Commands::instance()->add({id, title, aliases, key, key, fn});
    // Every command gets an action, so Settings › Keyboard Shortcuts can bind keys to any of them.
    auto* a = new QAction(title, this);
    a->setShortcutContext(Qt::WindowShortcut);
    // Holding a chord must not fire toggles over and over (Ctrl+S collapsing, then re-opening, the sidebar).
    static const QSet<QString> repeatable{"zoom-in", "zoom-out", "tab-right", "tab-left", "back", "forward", "next-tab", "prev-tab"};
    a->setAutoRepeat(repeatable.contains(id));
    connect(a, &QAction::triggered, this, [fn] { fn(QString()); });
    addAction(a);
    m_actionsById.insert(id, a);
    const auto eff = effectiveKeys(id);
    a->setShortcuts(eff);
    if (eff.value(0) != key) Commands::instance()->setShortcut(id, eff.value(0));
}

// Settings › Keyboard Shortcuts stores "keys.<id>" (portable text, "none" = unbound); empty = the shipped keys.
QList<QKeySequence> MainWindow::effectiveKeys(const QString& id) const {
    const QString ov = Database::setting("keys." + id).toString().trimmed();
    if (ov.isEmpty()) return m_defaultKeys.value(id);
    if (ov == "none") return {};
    const QKeySequence k(ov, QKeySequence::PortableText);
    return k.isEmpty() ? m_defaultKeys.value(id) : QList<QKeySequence>{k};
}

void MainWindow::applyShortcutOverrides() {
    for (auto it = m_actionsById.cbegin(); it != m_actionsById.cend(); ++it) {
        const auto keys = effectiveKeys(it.key());
        it.value()->setShortcuts(keys);
        Commands::instance()->setShortcut(it.key(), keys.value(0));
    }
}

// Escape closes whatever transient surface is open (palette, find, boosts, peek). Returns false when nothing was open,
// so Escape still reaches the page (exit fullscreen video, close a site's own dialog, ...).
bool MainWindow::closeTransient() {
    bool closed = false;
    if (m_palette && m_palette->isVisible()) { m_palette->hide(); closed = true; }
    if (m_find && m_find->isVisible()) { m_find->hide(); closed = true; }
    if (m_boosts && m_boosts->isVisible()) { m_boosts->hide(); closed = true; }
    if (m_extPop && m_extPop->isVisible()) { m_extPop->hide(); closed = true; }
    if (m_downloads && m_downloads->isVisible()) { m_downloads->hide(); closed = true; }
    if (m_switcher && m_switcher->isVisible()) { m_switcher->cancel(); closed = true; }
    if (m_peek) { m_peek->close(); closed = true; }
    if (!closed && m_active && m_active->readerShown()) { m_active->hideReader(); closed = true; }
    return closed;
}

void MainWindow::gotoSlot(int n) {
    if (n == 9) { newTab(); m_omnibox->focusAndSelect(); return; }      // 9 = "+ New Tab" (matches the Ctrl-hold badge)
    if (n <= 3) {                                                       // Ctrl+1..3: Personal / Work / Study workspaces
        const auto spaces = Workspace::instance()->spaces();
        if (n <= spaces.size()) Workspace::instance()->setCurrentSpace(spaces[n - 1].id);
        return;
    }
    n -= 3;                                                             // Ctrl+4..8: the 1st..5th favourite / tab
    QList<SlotTarget> visible;
    for (const auto& t : m_sidebar->slotTargets()) if (t.kind != SlotTarget::NewTab) visible << t;
    if (!visible.isEmpty()) {                                           // sidebar shown: follow what is on screen
        if (n - 1 >= visible.size()) return;
        const SlotTarget& t = visible[n - 1];
        if (t.kind == SlotTarget::Favorite) openPin(t.id, false); else activateTab(tabById(t.id));
        return;
    }
    auto* ws = Workspace::instance();
    QList<QPair<QString, bool>> entries;     // (id, isPin)
    QSet<QString> favIds;
    for (const auto& f : ws->favorites(ws->currentSpaceId())) { entries.push_back({f.id, true}); favIds.insert(f.id); }
    for (auto* t : currentTabs()) if (!favIds.contains(t->pinId())) entries.push_back({t->id(), false});
    if (entries.isEmpty()) return;
    const int idx = n == 9 ? int(entries.size()) - 1 : n - 1;
    if (idx < 0 || idx >= entries.size()) return;
    if (entries[idx].second) openPin(entries[idx].first, false);
    else activateTab(tabById(entries[idx].first));
}

void MainWindow::runStartAction(const QString& id) {
    if (id == "switcher") m_palette->open();
    else if (id == "settings") openSettings();
    else if (id == "import") openFirefoxOnboarding();
    else if (id == "split") splitAdd();
    else if (id == "notes") openLibrary("notes");
}

bool MainWindow::routeShortcut(const QKeySequence& k) {
    if (!isActiveWindow() && !(m_pip && m_pip->isActiveWindow())) return false;
    // Esc: close the open popover / palette first; with nothing open it leaves fullscreen (F11 or page fullscreen).
    if (k == QKeySequence(Qt::Key_Escape)) return closeTransient() || exitFullscreenIfAny();
    if (!k.isEmpty() && (k[0].keyboardModifiers() & Qt::ControlModifier)) m_ctrlUsed = true;          // a chord, not a Ctrl-hold
    if (m_badges && m_badges->isVisible()) m_badges->hide();
    // Ctrl+Z undoes a zap / unpin from the last 20 s; otherwise it stays the page's own undo.
    if (k == QKeySequence(Qt::CTRL | Qt::Key_Z) && undoLast(true)) return true;
    for (QAction* a : actions())
        if (a->isEnabled() && a->shortcuts().contains(k)) {
            if (!WebView::s_keyRepeat || a->autoRepeat()) a->trigger();   // a held key repeats only zoom / tab cycling
            return true;                                                  // ...but never reaches the page (Ctrl+S = Save As)
        }
    return false;
}

void MainWindow::registerCommands() {
    using K = QKeySequence;
    addCommand("new-tab", tr("New Tab"), {"new tab", "tab"}, K(Qt::CTRL | Qt::Key_N),
               [this](const QString&) { newTab(); m_omnibox->focusAndSelect(); }, {K(Qt::CTRL | Qt::Key_T)});
    addCommand("close-tab", tr("Close Tab"), {"close", "close tab"}, K(Qt::CTRL | Qt::Key_Q),
               [this](const QString&) { if (m_active) closeTab(m_active); }, {K(Qt::CTRL | Qt::Key_W)});
    addCommand("bookmarks", tr("Bookmarks"), {"bookmarks", "bookmark", "show bookmarks", "toggle bookmarks"},
               K(Qt::CTRL | Qt::SHIFT | Qt::Key_B), [this](const QString&) { toggleBookmarks(); });
    addCommand("fullscreen", tr("Toggle Fullscreen"), {"fullscreen", "full screen", "exit fullscreen"}, K(Qt::Key_F11),
               [this](const QString&) {
                   if (m_userFullscreen || m_pageFullscreen || isFullScreen()) exitFullscreenIfAny();
                   else setWindowFullscreen(true);
               });
    addCommand("downloads", tr("Downloads"), {"downloads", "download"}, K(Qt::CTRL | Qt::Key_J),
               [this](const QString&) { toggleDownloads(); });
    addCommand("swap-panes", tr("Swap Split Panes"), {"swap", "swap panes"}, {}, [this](const QString&) {
        if (auto* sv = m_active ? splitFor(m_active->spaceId()) : nullptr) sv->swapPanes(sv->focusedTab());
    });
    addCommand("default-browser", tr("Set as Default Browser"), {"default browser", "make default"}, {},
               [this](const QString&) { registerDefaultBrowser(); });
    addCommand("install-extension", tr("Install Extension from Chrome Web Store…"),
               {"install extension", "chrome web store", "web store", "crx"}, {}, [this](const QString& arg) {
                   if (!arg.isEmpty()) { installFromWebStore(arg); return; }
                   if (m_active && CrxInstaller::isStoreDetailUrl(m_active->url())) { installFromWebStore(m_active->url().toString()); return; }
                   bool ok = false;
                   const QString t = CustomModalDialog::getText(this, tr("Install from Chrome Web Store"),
                                                                tr("Store link or extension id"), {}, &ok, tr("Install"));
                   if (ok && !t.trimmed().isEmpty()) installFromWebStore(t.trimmed());
               });
    addCommand("load-unpacked", tr("Load Unpacked Extension…"), {"load unpacked", "unpacked extension"}, {}, [this](const QString&) {
        const QString dir = QFileDialog::getExistingDirectory(this, tr("Load unpacked extension (folder with manifest.json)"));
        if (!dir.isEmpty()) loadExtensionDir(dir);
    });
    addCommand("welcome", tr("Welcome & Import"), {"welcome", "import", "onboarding"}, {}, [this](const QString&) { openWelcome(); });
    addCommand("reopen-tab", tr("Reopen Closed Tab"), {"reopen", "undo close"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_T),
               [this](const QString&) { if (!m_closedUrls.isEmpty()) newTab(m_closedUrls.takeLast()); });
    addCommand("focus-address", tr("Focus Address Bar"), {"address"}, K(Qt::CTRL | Qt::Key_L),
               [this](const QString&) {
                   if (!m_topTabsMode && m_drawer) { m_palette->open(); return; }   // sidebar hidden: the palette is the URL bar
                   m_omnibox->focusAndSelect();
               });
    addCommand("command-bar", tr("Quick Switcher"), {"switcher", "commands"}, K(Qt::CTRL | Qt::Key_K),
               [this](const QString&) { m_palette->open(); });
    // Ctrl+S: Expanded (248px) <-> Compact (52px icons-only) with the 160ms slide. Hiding the sidebar completely
    // (auto-hide drawer on the left edge) moved to Ctrl+Alt+S and the header's sidebar button.
    addCommand("compact-sidebar", tr("Toggle Compact Sidebar"), {"compact", "compact sidebar", "collapse sidebar", "icons only",
               "rail", "narrow sidebar", "expand sidebar"}, K(Qt::CTRL | Qt::Key_S), [this](const QString&) {
        if (m_topTabsMode) { setTopTabs(false); return; }
        if (m_drawer) { setSidebarDrawer(false); return; }      // hidden: bring it back first
        setRail(!m_rail);
    });
    addCommand("toggle-sidebar", tr("Hide Sidebar"), {"sidebar", "fold", "toggle sidebar", "hide sidebar", "show sidebar"},
               K(Qt::CTRL | Qt::ALT | Qt::Key_S), [this](const QString&) { toggleSidebarFold(); });
    addCommand("find", tr("Find in Page"), {"find", "search page"}, K(Qt::CTRL | Qt::Key_F),
               [this](const QString&) { openFind(); });
    addCommand("toggle-layout", tr("Tabs on Top / Side"), {"tabs on top", "top tabs", "side tabs", "layout"},
               K(Qt::CTRL | Qt::SHIFT | Qt::Key_S), [this](const QString&) { setTopTabs(!m_topTabsMode); });
    addCommand("split", tr("Toggle Split View"), {"split", "split view", "toggle split view", "side by side"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_V),
               [this](const QString&) {
                   auto* sv = m_active ? splitFor(m_active->spaceId()) : nullptr;
                   if (sv && sv->contains(m_active)) unsplit(); else splitAdd();   // toggles
               }, {K(Qt::CTRL | Qt::ALT | Qt::Key_N)});
    addCommand("extensions", tr("Open Extensions"), {"extensions", "extension", "addons", "plugins", "open extensions"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_E),
               [this](const QString&) { toggleExtensions(); });
    addCommand("unsplit", tr("Exit Split View"), {"unsplit", "close split"}, {}, [this](const QString&) { unsplit(); });
    addCommand("reader", tr("Toggle Reader Mode"), {"reader", "read", "reading mode", "reader mode", "markdown"},
               K(Qt::CTRL | Qt::SHIFT | Qt::Key_R), [this](const QString&) { toggleReader(); });
    addCommand("hide", tr("Zap Element"), {"zap", "hide", "hide anything", "zap element"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_H),
               [this](const QString&) { startHidePicker(); });
    addCommand("boosts", tr("Site Boosts"), {"boosts", "site boosts", "site settings"}, {}, [this](const QString&) { openBoosts(); });
    addCommand("restore-hidden", tr("Hidden Elements Manager"), {"unhide", "restore hidden", "hidden elements", "hidden"},
               K(Qt::CTRL | Qt::SHIFT | Qt::Key_U), [this](const QString&) { restoreHidden(); });
    addCommand("site-css", tr("Edit Style for This Site"), {"css", "style", "custom css"}, {},
               [this](const QString&) { editSiteCss(); });
    addCommand("capture", tr("Capture Page…"), {"capture", "screenshot"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_Y),
               [this](const QString& arg) {
                   if (arg.startsWith("full")) { capture("full"); return; }
                   if (arg.startsWith("reg")) { capture("region"); return; }
                   if (arg.startsWith("vis")) { capture("visible"); return; }
                   QMenu m;
                   m.addAction(tr("Visible Area"), [this] { capture("visible"); });
                   m.addAction(tr("Select Region"), [this] { capture("region"); });
                   m.addAction(tr("Full Page"), [this] { capture("full"); });
                   m.exec(QCursor::pos());
               });
    addCommand("capture-full", tr("Capture Full Page"), {"capture full", "full screenshot"}, {},
               [this](const QString&) { capture("full"); });
    addCommand("capture-region", tr("Capture Region"), {"capture region"}, {}, [this](const QString&) { capture("region"); });
    addCommand("pip", tr("Picture in Picture"), {"pip", "picture in picture", "pop out video"},
               K(Qt::CTRL | Qt::SHIFT | Qt::Key_P), [this](const QString&) { togglePip(); });
    addCommand("private", tr("New Private Window"), {"private window", "incognito", "inprivate", "guest", "guest window"},
               K(Qt::CTRL | Qt::SHIFT | Qt::Key_N), [this](const QString&) { openNewWindow({"--private"}); });
    addCommand("private-tab", tr("New Private Tab"), {"private tab", "private"}, {},
               [this](const QString&) { newTab({}, true, true); m_omnibox->focusAndSelect(); });
    addCommand("new-window", tr("New Window"), {"new window", "window"}, {}, [this](const QString&) { openNewWindow({"--window"}); });
    addCommand("zoom-in", tr("Zoom In"), {"zoom in"}, K(Qt::CTRL | Qt::Key_Equal), [this](const QString&) { zoomStep(1); },
               {K(Qt::CTRL | Qt::Key_Plus), K(Qt::CTRL | Qt::SHIFT | Qt::Key_Equal)});
    addCommand("zoom-out", tr("Zoom Out"), {"zoom out"}, K(Qt::CTRL | Qt::Key_Minus), [this](const QString&) { zoomStep(-1); });
    addCommand("zoom-reset", tr("Actual Size"), {"zoom reset", "actual size"}, K(Qt::CTRL | Qt::Key_0),
               [this](const QString&) { zoomStep(0); });
    addCommand("reload", tr("Reload"), {"reload", "refresh"}, K(Qt::Key_F5),
               [this](const QString&) { if (auto* v = activeView()) v->reload(); }, {K(Qt::CTRL | Qt::Key_R)});
    addCommand("back", tr("Back"), {"back"}, K(Qt::ALT | Qt::Key_Left), [this](const QString&) { if (auto* v = activeView()) v->goBack(); });
    addCommand("forward", tr("Forward"), {"forward"}, K(Qt::ALT | Qt::Key_Right),
               [this](const QString&) { if (auto* v = activeView()) v->goForward(); });
    // Ctrl+Tab: most-recently-used switcher (hold Ctrl, tap Tab, release); Ctrl+PgDn / PgUp step in sidebar order.
    addCommand("next-tab", tr("Switch to Recent Tab"), {"next tab", "recent tab"}, K(Qt::CTRL | Qt::Key_Tab),
               [this](const QString&) { mruStep(1); });
    addCommand("prev-tab", tr("Switch to Recent Tab (Reverse)"), {"previous tab"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab),
               [this](const QString&) { mruStep(-1); }, {K(Qt::CTRL | Qt::SHIFT | Qt::Key_Backtab)});
    addCommand("tab-right", tr("Next Tab in List"), {"tab right"}, K(Qt::CTRL | Qt::Key_PageDown), [this](const QString&) { cycleTab(1); });
    addCommand("tab-left", tr("Previous Tab in List"), {"tab left"}, K(Qt::CTRL | Qt::Key_PageUp), [this](const QString&) { cycleTab(-1); });
    // Ctrl+1..3 switch workspace (Personal / Work / Study); Ctrl+4..8 jump to favourite / tab 1..5 in sidebar order
    // (hold Ctrl to see the badges); Ctrl+9 = New Tab.
    for (int i = 1; i <= 9; ++i)
        addCommand(QString("goto-%1").arg(i), i <= 3 ? tr("Switch to Workspace %1").arg(i) : tr("Go to Tab %1").arg(i - 3),
                   {i <= 3 ? QString("workspace %1").arg(i) : QString("tab %1").arg(i - 3)},
                   K(QKeyCombination(Qt::CTRL, Qt::Key(Qt::Key_0 + i))), [this, i](const QString&) { gotoSlot(i); });
    for (int i = 1; i <= 9; ++i)
        addCommand(QString("space-%1").arg(i), tr("Go to Space %1").arg(i), {QString("space %1").arg(i)},
                   K(QKeyCombination(Qt::ControlModifier | Qt::AltModifier, Qt::Key(Qt::Key_0 + i))), [i](const QString&) {
                       const auto spaces = Workspace::instance()->spaces();
                       if (i <= spaces.size()) Workspace::instance()->setCurrentSpace(spaces[i - 1].id);
                   });
    addCommand("switch-profile", tr("Switch Google Account / Profile"), {"switch account", "profile", "account", "google account"},
               K(Qt::CTRL | Qt::ALT | Qt::Key_P), [this](const QString&) {
                   if (m_drawer) setSidebarDrawer(false);
                   if (m_topTabsMode) setTopTabs(false);
                   QTimer::singleShot(0, m_sidebar, &Sidebar::openAccountSwitcher);
               });
    addCommand("new-space", tr("New Space"), {"new space", "space"}, {}, [this](const QString& name) {
        if (!name.isEmpty()) {
            auto* ws = Workspace::instance();
            const auto pal = Workspace::palette();
            const Space s = ws->addSpace(name, pal[ws->spaces().size() % pal.size()], ws->currentSpace().profileId);
            ws->setCurrentSpace(s.id);
            return;
        }
        SpaceDialog d(QString(), this);
        if (d.exec() == QDialog::Accepted) Workspace::instance()->setCurrentSpace(d.resultSpaceId());
    });
    addCommand("edit-space", tr("Edit This Space"), {"edit space", "rename space"}, {},
               [this](const QString&) { SpaceDialog d(Workspace::instance()->currentSpaceId(), this); d.exec(); });
    addCommand("dark", tr("Dark Mode"), {"dark mode", "dark"}, {}, [](const QString&) { Theme::instance()->setMode(Theme::Mode::Dark); });
    addCommand("light", tr("Light Mode"), {"light mode", "light"}, {}, [](const QString&) { Theme::instance()->setMode(Theme::Mode::Light); });
    addCommand("system-theme", tr("Match Windows Theme"), {"system theme", "auto theme"}, {},
               [](const QString&) { Theme::instance()->setMode(Theme::Mode::System); });
    addCommand("import-arc", tr("Import from Arc"), {"import arc", "arc"}, {}, [this](const QString&) { runImport("arc"); });
    addCommand("import-chrome", tr("Import from Chrome"), {"import chrome"}, {}, [this](const QString&) { runImport("chrome"); });
    addCommand("import-edge", tr("Import from Edge"), {"import edge"}, {}, [this](const QString&) { runImport("edge"); });
    addCommand("import-brave", tr("Import from Brave"), {"import brave"}, {}, [this](const QString&) { runImport("brave"); });
    addCommand("import-firefox", tr("Import from Firefox"), {"import firefox", "firefox"}, K(Qt::CTRL | Qt::ALT | Qt::Key_I),
               [this](const QString&) { openFirefoxOnboarding(); });
    addCommand("clear-cache", tr("Clear Cache"), {"clear cache"}, {}, [this](const QString&) {
        WebView* v = activeView();
        if (!v) { toast(tr("Open a tab first")); return; }
        v->clearCache([this](bool ok) { toast(ok ? tr("Cache cleared for this profile") : tr("Couldn't clear the cache")); });
    });
    addCommand("clear-history", tr("Clear History"), {"clear history"}, {}, [this](const QString&) {
        if (CustomModalDialog::question(this, tr("Clear History"), tr("Delete all browsing history? This can't be undone."),
                                        tr("Clear History"), true)) {
            Database::exec("DELETE FROM history");
            toast(tr("History cleared"));
        }
    });
    addCommand("translate", tr("Translate Page"), {"translate"}, {}, [this](const QString&) { translatePage(false); });
    addCommand("always-translate", tr("Always Translate This Site"), {"always translate"}, {},
               [this](const QString&) { translatePage(true); });
    addCommand("never-translate", tr("Stop Translating This Site"), {"never translate", "stop translating"}, {},
               [this](const QString&) {
                   if (!m_active) return;
                   Database::exec("DELETE FROM translate_rules WHERE kind='site' AND value=?", {SiteStore::hostKey(m_active->url())});
                   if (const QString l = m_pageLang.value(m_active); !l.isEmpty())
                       Database::exec("DELETE FROM translate_rules WHERE kind='lang' AND value=?", {l});
                   toast(tr("Won't translate this site automatically"));
               });
    addCommand("keep-awake", tr("Keep This Site Awake"), {"keep awake", "awake"}, {}, [this](const QString&) {
        if (!m_active) return;
        m_active->setKeepAwake(!m_active->keepAwake());
        toast(m_active->keepAwake() ? tr("This tab won't be suspended") : tr("This tab can be suspended again"));
    });
    addCommand("pin-tab", tr("Pin Tab"), {"pin", "pin tab"}, K(Qt::CTRL | Qt::Key_D),
               [this](const QString&) { if (m_active) pinTab(m_active, {}); });
    addCommand("favorite-tab", tr("Add Tab to Favorites"), {"favorite", "favourite"}, {},
               [this](const QString&) { if (m_active) pinTab(m_active, {}, true); });
    addCommand("new-folder", tr("New Pin Folder"), {"new folder", "folder"}, {}, [this](const QString& name) {
        QString n = name;
        if (n.isEmpty()) n = CustomModalDialog::getText(this, tr("New Folder"), tr("Name"));
        if (!n.isEmpty()) Workspace::instance()->addFolder(Workspace::instance()->currentSpaceId(), n);
    });
    addCommand("new-live-folder", tr("New Live Folder (RSS)"), {"new live folder", "live folder", "rss", "feed"}, {},
               [this](const QString& arg) {
                   QString u = arg;
                   if (u.isEmpty() && m_active) u = m_active->url().toString();
                   bool ok = false;
                   u = CustomModalDialog::getText(this, tr("New Live Folder"), tr("Feed or site URL"), u, &ok);
                   if (!ok || u.trimmed().isEmpty()) return;
                   const QUrl url = QUrl::fromUserInput(u.trimmed());
                   Workspace::instance()->addFolder(Workspace::instance()->currentSpaceId(), url.host(), {}, url.toString());
               });
    addCommand("new-group", tr("New Tab Group"), {"new group", "group"}, {}, [this](const QString& name) {
        QString n = name;
        if (n.isEmpty()) n = CustomModalDialog::getText(this, tr("New Tab Group"), tr("Name"));
        if (n.isEmpty()) return;
        auto* ws = Workspace::instance();
        const auto pal = Workspace::palette();
        const TabGroup g = ws->addGroup(ws->currentSpaceId(), n, pal[ws->groups(ws->currentSpaceId()).size() % pal.size()]);
        if (m_active && m_active->pinId().isEmpty()) m_active->setGroupId(g.id);
    });
    addCommand("devtools", tr("Developer Tools"), {"devtools", "inspect"}, K(Qt::Key_F12),
               [this](const QString&) { if (auto* v = activeView()) v->openDevTools(); }, {K(Qt::CTRL | Qt::SHIFT | Qt::Key_I)});
    addCommand("view-source", tr("View Page Source"), {"view source", "source"}, K(Qt::CTRL | Qt::Key_U), [this](const QString&) {
        WebView* v = activeView();
        if (!v || v->url().isEmpty() || v->url().scheme() == "view-source") return;
        newTab(QUrl("view-source:" + v->url().toString(QUrl::FullyEncoded)), true);
    });
    // ---- flagship layer
    addCommand("mode-toggle", tr("Switch to Minimalistic / Normal Mode"),
               {"zen", "zen mode", "minimal", "minimalistic", "minimalistic mode", "normal mode", "low ram", "ultra low ram", "mode"},
               K(Qt::CTRL | Qt::SHIFT | Qt::Key_M), [this](const QString&) { setZenMode(!m_zen); });
    addCommand("ai-panel", tr("Atlas Intelligence"), {"ai", "chatgpt", "claude", "gemini", "assistant", "ai panel", "intelligence"},
               K(Qt::CTRL | Qt::Key_E), [this](const QString&) { toggleAiPanel(); });
    addCommand("undo", tr("Undo Last Zap / Unpin"), {"undo", "undo zap", "undo unpin"}, {},
               [this](const QString&) { if (!undoLast(false)) toast(tr("Nothing to undo")); });
    addCommand("copy-clean", tr("Copy Clean Link"), {"copy clean link", "clean link", "copy link"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_C),
               [this](const QString&) { copyCleanLink(); });
    addCommand("qr", tr("QR Code for This Page"), {"qr", "qr code", "send to phone"}, {}, [this](const QString&) { showQr(); });
    addCommand("check-updates", tr("Check for Updates"), {"update", "updates", "check for updates"}, {}, [this](const QString&) {
        if (Updater::buildCommit().isEmpty()) { toast(tr("This is a local build · updates come from the GitHub release")); return; }
        m_updater->checkNow();
        toast(tr("Checking GitHub for a newer build…"));
    });
    for (int i = 1; i <= 5; ++i)      // Alt+1..5: Spaces (each Space carries its own profile / Google account)
        addCommand(QString("alt-space-%1").arg(i), tr("Switch to Space / Profile %1").arg(i), {QString("profile %1").arg(i)},
                   K(QKeyCombination(Qt::AltModifier, Qt::Key(Qt::Key_0 + i))), [i](const QString&) {
                       const auto spaces = Workspace::instance()->spaces();
                       if (i <= spaces.size()) Workspace::instance()->setCurrentSpace(spaces[i - 1].id);
                   });
    addCommand("settings", tr("Settings"), {"settings", "preferences", "options"}, K(Qt::CTRL | Qt::Key_Comma),
               [this](const QString&) { openSettings(); });
    addCommand("record-performance", tr("Record Performance (30 seconds)"), {"performance", "lag", "record performance", "slow"}, {},
               [this](const QString&) { recordPerformance(); });
    addCommand("welcome-tour", tr("Replay Welcome Tour"), {"welcome", "tour", "onboarding", "replay welcome tour"}, {},
               [this](const QString&) { QTimer::singleShot(0, this, [this] { openWelcome(); }); });
    addCommand("adblock-site", tr("Toggle Ad Blocking on This Site"), {"adblock", "block ads"}, {}, [this](const QString&) {
        if (!m_active) return;
        const QString h = m_active->url().host().toLower();
        auto* ab = AdBlocker::instance();
        ab->setSiteAllowed(h, !ab->isSiteAllowed(h));
        toast(ab->isSiteAllowed(h) ? tr("Ads allowed on %1").arg(h) : tr("Blocking ads on %1").arg(h));
        if (auto* v = activeView()) v->reload();
    });
    addCommand("new-profile", tr("New Profile"), {"new profile", "profile"}, {}, [this](const QString& name) {
        QString n = name;
        if (n.isEmpty()) n = CustomModalDialog::getText(this, tr("New Profile"), tr("Name"));
        if (!n.isEmpty()) toast(tr("Profile \"%1\" created — link it to a Space to use it").arg(Workspace::instance()->addProfile(n).name));
    });
    addCommand("copy-url", tr("Copy URL"), {"copy url", "copy link"}, {}, [this](const QString&) {
        if (m_active) { QApplication::clipboard()->setText(m_active->url().toString()); toast(tr("Link copied")); }
    });
    addCommand("shortcuts", tr("Keyboard Shortcuts"), {"shortcuts", "keyboard shortcuts", "cheat sheet", "keys", "hotkeys"},
               K(Qt::CTRL | Qt::Key_Slash), [this](const QString&) { ShortcutSheet::toggle(this); });
    addCommand("clear-site-data", tr("Clear Site Data"), {"clear site data", "clear cookies", "forget site", "reset site"}, {},
               [this](const QString&) {
        WebView* v = activeView();
        if (!v || !v->url().isValid() || !v->url().scheme().startsWith("http")) { toast(tr("Open a website first")); return; }
        const QString origin = v->url().scheme() + "://" + v->url().host() + (v->url().port() > 0 ? ":" + QString::number(v->url().port()) : QString());
        const QString host = v->url().host();
        QPointer<WebView> vp(v);
        QPointer<MainWindow> self(this);
        v->callDevTools("Storage.clearDataForOrigin", QJsonObject{{"origin", origin}, {"storageTypes", "all"}},
                        [self, vp, host](const QString&) {
            if (!self) return;
            self->toast(tr("Cleared cookies and storage for %1").arg(host));
            if (vp) vp->reload();
        });
    });
    addCommand("switch-space", tr("Switch Space"), {"switch space", "space", "next space", "go to space"}, {},
               [this](const QString& arg) {
        auto* ws = Workspace::instance();
        const auto spaces = ws->spaces();
        if (spaces.size() < 2) { toast(tr("Only one Space so far · type > new space Work")); return; }
        if (!arg.isEmpty()) {
            for (const auto& sp : spaces)
                if (sp.name.compare(arg, Qt::CaseInsensitive) == 0 || fuzzyScore(sp.name, arg) >= 50) { ws->setCurrentSpace(sp.id); return; }
        }
        int i = 0;
        for (; i < spaces.size(); ++i) if (spaces[i].id == ws->currentSpaceId()) break;
        ws->setCurrentSpace(spaces[(i + 1) % spaces.size()].id);
    });
    addCommand("mute", tr("Mute / Unmute Tab"), {"mute", "unmute"}, K(Qt::CTRL | Qt::Key_M), [this](const QString&) {
        if (auto* v = activeView()) {
            v->setMuted(!v->isMuted());
            toast(v->isMuted() ? tr("Tab muted") : tr("Tab unmuted"));
            scheduleRebuild();
        }
    });
}

// ================================================================== tabs
QList<BrowserTab*> MainWindow::spaceTabs(const QString& spaceId) const {
    QList<BrowserTab*> out;
    for (auto* t : m_tabs) if (t->spaceId() == spaceId) out.push_back(t);
    return out;
}

QList<BrowserTab*> MainWindow::currentTabs() const { return spaceTabs(Workspace::instance()->currentSpaceId()); }

BrowserTab* MainWindow::tabById(const QString& id) const {
    for (auto* t : m_tabs) if (t->id() == id) return t;
    return nullptr;
}

WebView* MainWindow::activeView() const {
    if (!m_active) return nullptr;
    if (auto* sv = splitFor(m_active->spaceId()); sv && sv->contains(m_active) && sv->focusedTab())
        return sv->focusedTab()->view();
    return m_active->view();
}

BrowserTab* MainWindow::newTab(const QUrl& url, bool activate, bool inPrivate) {
    Space s = Workspace::instance()->currentSpace();
    bool routed = false;
    if (!url.isEmpty() && !m_restoring && !s_privateWindow)          // Space routing rules: "github.com -> Work"
        if (const QString sid = routedSpace(url); !sid.isEmpty() && sid != s.id) { s = Workspace::instance()->space(sid); routed = true; }
    auto* t = new BrowserTab(s.id, s.profileId, url, inPrivate || s_privateWindow, m_stack);
    addTab(t, activate);
    if (routed && !activate) toast(tr("Opened in %1").arg(s.name));
    return t;
}

void MainWindow::openUrl(const QUrl& url, bool inNewTab) {
    if (!inNewTab && m_active) {
        m_active->ensureView()->navigate(url);
        activateTab(m_active);
        return;
    }
    newTab(url, true);
}

void MainWindow::addTab(BrowserTab* t, bool activate) {
    // New tabs go right after the active one (within the same space).
    int at = m_tabs.size();
    if (m_active && !m_restoring && m_active->spaceId() == t->spaceId()) at = m_tabs.indexOf(m_active) + 1;
    m_tabs.insert(at, t);
    if (t->parentWidget() != m_stack) t->setParent(m_stack);
    m_stack->addWidget(t);
    wireTab(t);
    if (activate) activateTab(t);
    else scheduleRebuild();
}

void MainWindow::wireTab(BrowserTab* t) {
    connect(t, &BrowserTab::startAction, this, &MainWindow::runStartAction);
    connect(t, &BrowserTab::changed, this, [this, t] {
        if (t == m_active) {
            m_omnibox->setCurrentUrl(t->url());
            setWindowTitle(t->title() + " — Atlas");
            updateNavState();
            updateBookmarkStar();
        }
        scheduleRebuild();
    });
    connect(t, &BrowserTab::viewCreated, this, [this, t](WebView* v) { wireView(t, v); });
    if (t->view()) wireView(t, t->view());
}

void MainWindow::wireView(BrowserTab* t, WebView* v) {
    QPointer<BrowserTab> tp(t);
    connect(v, &WebView::historyChanged, this, [this, t] { if (t == m_active) updateNavState(); });
    connect(v, &WebView::newWindowRequested, this,
            [this, tp](const QUrl& url, com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args) {
                if (tp) handleNewWindow(tp, url, args);
            });
    connect(v, &WebView::webMessage, this, [this, tp](const QJsonObject& m) { if (tp) handleWebMessage(tp, m); });
    connect(v, &WebView::closeRequested, this, [this, tp] { if (tp) closeTab(tp); });
    connect(v, &WebView::downloadStarted, this, [this](const QString& id, const QString& name, qint64 total, const QString& src) {
        ensureDownloads();
        m_downloads->started(id, name, total, contentGlobalRect(), src);
        if (!s_privateWindow)          // Library > Downloads keeps the list (never in a private window)
            Database::exec("INSERT OR REPLACE INTO download_history(id,name,url,bytes,state,started) VALUES(?,?,?,?,'in_progress',?)",
                           {id, name, src, total, QDateTime::currentMSecsSinceEpoch()});
    });
    connect(v, &WebView::downloadPaused, this, [](const QString& id, bool paused) {
        Database::exec("UPDATE download_history SET state=? WHERE id=?", {paused ? "paused" : "in_progress", id});
    });
    connect(v, &WebView::downloadProgress, this, [this](const QString& id, qint64 a, qint64 b) { if (m_downloads) m_downloads->progress(id, a, b); });
    connect(v, &WebView::downloadFinished, this, [this](const QString& id, bool ok, const QString& path) {
        if (m_downloads) m_downloads->finished(id, ok, path);
        Database::exec("UPDATE download_history SET state=?,path=?,finished=?,bytes=CASE WHEN ?>0 THEN ? ELSE bytes END WHERE id=?",
                       {ok ? "done" : "failed", path, QDateTime::currentMSecsSinceEpoch(), QFileInfo(path).size(), QFileInfo(path).size(), id});
        if (ok && path.endsWith(".crx", Qt::CaseInsensitive)) installCrxFile(path);   // Chrome extension: unpack + load
    });
    connect(v, &WebView::blockedCountChanged, this, [this, v](int n) {
        if (m_boosts && m_boosts->isVisible() && v == activeView()) m_boosts->setBlockedCount(n);
    });
    connect(v, &WebView::pageFocused, this, [this] {
        // Clicking into the page moves Windows focus to the WebView2 HWND without a Qt focus-out on the pill:
        // drop the edit state so the pill shows the clean domain again instead of a truncated full URL.
        if (m_omnibox && m_omnibox->hasFocus()) m_omnibox->clearFocus();
    });
    connect(v, &WebView::statusTextChanged, this, [this, v](const QString& text) {
        if (v == activeView() || (m_active && v == m_active->view())) showLinkPill(text);
    });
    connect(v, &WebView::iconChanged, this, [tp](const QIcon& ic) { if (tp) FaviconCache::instance()->store(tp->url(), ic); });
    connect(v, &WebView::zoomChanged, this, [this, v] { if (v == activeView()) updateZoomBadge(); });
    connect(v, &WebView::extensionInstallRequested, this, [this, v](const QString& id) { installFromWebStore(id, v); });
    connect(v, &WebView::notificationBlocked, this, [this, v] {
        static QSet<QString> told;
        const QString h = v->url().host();
        if (v == activeView() && !told.contains(h)) { told.insert(h); toast(tr("Blocked a notification request from %1").arg(h)); }
    });
    if (m_zen && t != m_active) v->setMemoryTargetLow(true);
    connect(v, &WebView::navigationCompleted, this, [this, tp](bool ok) {
        if (tp && tp == m_active) updateZoomBadge();
        if (tp) m_mediaCtl->pageNavigated(tp);
        if (!tp || !ok) return;
        if (!tp->isPrivate()) Search::instance()->recordVisit(tp->url(), tp->title());
        m_markdownHints.remove(tp);
    });
    connect(v, &WebView::titleChanged, this, [tp](const QString& title) {
        if (tp && !tp->isPrivate()) Search::instance()->recordVisit(tp->url(), title);
    });
    connect(v, &WebView::audioChanged, this, [this, tp](bool playing, bool) {
        if (!tp) return;
        m_mediaCtl->onAudio(tp, playing);
        scheduleRebuild();
    });
    connect(v, &WebView::fullscreenChanged, this, [this](bool fs) {
        // HTML5 fullscreen: hide all chrome (sidebar, header bar, margins) and go full-screen
        if (fs && !isFullScreen()) m_wasMaximized = isMaximized();
        m_pageFullscreen = fs;
        if (fs) showFullScreen();
        else if (!m_userFullscreen) { if (m_wasMaximized) showMaximized(); else showNormal(); }   // F11 outlives a video
        applyShellLayout();
    });
}

void MainWindow::handleNewWindow(BrowserTab* source, const QUrl& url,
                                 com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args) {
    BOOL user = FALSE;
    args->get_IsUserInitiated(&user);
    com::ComPtr<ICoreWebView2WindowFeatures> features;
    args->get_WindowFeatures(features.put());
    BOOL hasSize = FALSE;
    if (features) features->get_HasSize(&hasSize);
    if (hasSize) {
        // Popup with explicit size (OAuth, payment): adopt it as a tab so window.opener keeps working.
        auto* t = new BrowserTab(source->spaceId(), source->profileId(), source->isPrivate(), args, m_stack);
        addTab(t, true);
        return;
    }
    args->put_Handled(TRUE);
    const bool background = QApplication::keyboardModifiers() & Qt::ControlModifier;
    Space s = Workspace::instance()->space(source->spaceId());
    if (!source->isPrivate())
        if (const QString sid = routedSpace(url); !sid.isEmpty() && sid != s.id) {
            s = Workspace::instance()->space(sid);
            auto* rt = new BrowserTab(s.id, s.profileId, url, false, m_stack);
            addTab(rt, !background);
            return;
        }
    auto* t = new BrowserTab(s.id, source->profileId(), url, source->isPrivate(), m_stack);
    t->setGroupId(source->groupId());
    addTab(t, !background);
    Q_UNUSED(user);
}

void MainWindow::activateTab(BrowserTab* t) {
    if (!t) return;
    if (t->spaceId() != Workspace::instance()->currentSpaceId()) {
        m_activeBySpace[t->spaceId()] = t->id();
        Workspace::instance()->setCurrentSpace(t->spaceId()); // switchSpace() will show it
        return;
    }
    if (m_pip && m_pip->tab() == t) m_pip->close();      // coming back: the floating video docks into its tab again
    if (m_perfProbe && m_perfProbe->running() && t != m_active) {   // Record Performance: switch until idle again
        auto clock = std::make_shared<QElapsedTimer>();
        clock->start();
        QTimer::singleShot(0, this, [this, clock] { m_perfTabSwitchMs << clock->nsecsElapsed() / 1e6; });
    }
    // Smoke runs ask where a switch spends its time (m_switchPhases); nobody else pays for it.
    QElapsedTimer phaseClock;
    if (m_switchPhases) phaseClock.start();
    const auto phase = [&](const char* name) {
        if (!m_switchPhases) return;
        (*m_switchPhases)[QLatin1String(name)] += phaseClock.nsecsElapsed() / 1e6;
        phaseClock.restart();
    };
    BrowserTab* prev = m_active;
    touchMru(t);
    if (m_zen) {
        if (t->view()) t->view()->setMemoryTargetLow(false);
        if (prev && prev != t) scheduleZenSuspend(prev);   // Zen: the tab you leave is suspended 3 s later
    }
    if (m_linkPill) m_linkPill->hide();
    m_active = t;
    m_activeBySpace[t->spaceId()] = t->id();

    SplitView* sv = splitFor(t->spaceId());
    if (sv && sv->contains(t)) {
        m_stack->setCurrentWidget(sv);
        sv->setFocusedTab(t);
        for (auto* x : sv->tabs()) x->activate();
    } else {
        m_stack->setCurrentWidget(t);
        phase("stack");
        t->activate();
    }
    phase("show page");
    if (prev && prev != t) {
        SplitView* psv = splitFor(prev->spaceId());
        const bool prevInSplit = psv && psv->contains(prev);
        const bool stillVisible = prevInSplit && psv == sv && sv->contains(t);
        if (!stillVisible) {
            if (prevInSplit) { for (auto* x : psv->tabs()) x->deactivate(); }
            else prev->deactivate();
        }
    }
    phase("hide previous");
    // Auto-floating video: leaving a tab whose <video> is playing pops it into the floating window.
    if (prev && prev != t && !m_pip && prev->view() && prev->isPlayingAudio()
        && Database::setting("media.autoPip", true).toBool()
        && !(sv && sv->contains(prev))) {
        QPointer<BrowserTab> pt = prev;
        prev->view()->executeScript(
            "(function(){return [].some.call(document.querySelectorAll('video'),function(v){"
            "return !v.paused&&!v.ended&&v.readyState>2&&v.videoWidth>0;});})()",
            [this, pt](const QString& json) {
                if (json.trimmed() == "true" && pt && pt != m_active && !m_pip) openPipFor(pt);
            });
    }
    phase("video check");
    m_omnibox->setCurrentUrl(t->url());
    phase("address bar");
    setWindowTitle(t->title() + " — Atlas");
    phase("window title");
    updateBookmarkStar();
    updateZoomBadge();
    phase("star and badges");
    if (t->url().isEmpty()) { if (m_zen) m_palette->open(); else m_omnibox->focusAndSelect(); }
    else if (t->view()) t->view()->focusPage();
    phase("focus");
    updateNavState();
    scheduleRebuild();
    phase("rest");
}

void MainWindow::closeTab(BrowserTab* t) {
    // A tab can be asked to close twice in one moment (window.close() and a click, a double-click on ×): the second
    // request finds it gone and does nothing (no second "recently closed" entry, no second tab activation).
    if (!t || !m_tabs.contains(t)) return;
    if (m_pip && m_pip->tab() == t) m_pip->close();
    if (!t->url().isEmpty() && !t->isPrivate()) { m_closedUrls.push_back(t->url()); m_closedTitles.insert(t->url().toString(), t->title()); }
    while (m_closedUrls.size() > 25) m_closedTitles.remove(m_closedUrls.takeFirst().toString());
    // Split view: take the tab out first. With one pane left the split ends; the closing tab is never re-shown
    // (the old order re-activated it on its way out, recreating its page for a moment).
    BrowserTab* partner = nullptr;              // the page that stays when a two-pane split ends
    if (auto* sv = splitFor(t->spaceId()); sv && sv->contains(t)) {
        sv->removeTab(t);
        if (sv->tabs().size() < 2) { partner = sv->tabs().value(0); unsplitSpace(t->spaceId(), partner, t); }
        else saveSplit(t->spaceId());
    }
    const QList<BrowserTab*> list = spaceTabs(t->spaceId());
    const int idx = list.indexOf(t);
    m_tabs.removeAll(t);
    m_markdownHints.remove(t);
    m_pageLang.remove(t);
    if (!t->customTitle().isEmpty() && !s_ephemeral) Database::setSetting("tabTitle." + t->id(), QString());
    m_mediaCtl->tabClosed(t);
    const bool wasActive = t == m_active;
    if (!wasActive && m_activeBySpace.value(t->spaceId()) == t->id()) m_activeBySpace.remove(t->spaceId());
    m_stack->removeWidget(t);
    t->deleteLater();
    if (wasActive) {
        m_active = nullptr;
        const QList<BrowserTab*> rest = spaceTabs(t->spaceId());
        if (partner && rest.contains(partner)) activateTab(partner);
        else if (!rest.isEmpty()) activateTab(rest.value(std::min(idx, int(rest.size()) - 1)));
        else {
            if (m_activeBySpace.value(t->spaceId()) == t->id()) m_activeBySpace.remove(t->spaceId());
            showCurrent();
        }
    }
    scheduleRebuild();
}

void MainWindow::cycleTab(int delta) {
    const auto list = currentTabs();
    if (list.size() < 2) return;
    const int i = list.indexOf(m_active);
    activateTab(list[(i + delta + list.size()) % list.size()]);
}

void MainWindow::openPin(const QString& pinId, bool inNewTab) {
    const Pin p = Workspace::instance()->pin(pinId);
    if (p.id.isEmpty()) return;
    if (!inNewTab)
        for (auto* t : currentTabs())
            if (t->pinId() == pinId) { activateTab(t); return; }
    auto* t = newTab(QUrl(p.url), false);
    if (!inNewTab) t->setPinId(pinId);
    activateTab(t);
}

void MainWindow::pinTab(BrowserTab* t, const QString& folderId, bool favorite) {
    if (!t || t->url().isEmpty()) return;
    const Pin p = Workspace::instance()->addPin(t->spaceId(), t->title(), t->url().toString(), folderId, favorite);
    t->setPinId(p.id);
    t->setGroupId({});
    toast(favorite ? tr("Added to Favorites") : tr("Pinned"));
}

void MainWindow::showTabMenu(BrowserTab* t, const QPoint& pos) {
    if (!t) return;
    auto* ws = Workspace::instance();
    QMenu m;
    m.addAction(tr("Reload"), [t] { if (t->view()) t->view()->reload(); });
    m.addAction(tr("Duplicate"), [this, t] { newTab(t->url(), true, t->isPrivate()); });
    m.addAction(tr("Copy Link"), [t] { QApplication::clipboard()->setText(t->url().toString()); });
    m.addSeparator();
    if (t->pinId().isEmpty()) {
        m.addAction(tr("Pin Tab"), [this, t] { pinTab(t, {}); });
        m.addAction(tr("Add to Favorites"), [this, t] { pinTab(t, {}, true); });
    }
    auto* awake = m.addAction(tr("Keep This Site Awake"), [t] { t->setKeepAwake(!t->keepAwake()); });
    awake->setCheckable(true);
    awake->setChecked(t->keepAwake());
    if (t->view()) m.addAction(t->view()->isMuted() ? tr("Unmute") : tr("Mute"), [t] { t->view()->setMuted(!t->view()->isMuted()); });
    m.addAction(tr("Add to New Group"), [this, t] {
        const QString n = CustomModalDialog::getText(this, tr("New Tab Group"), tr("Group name"), tr("New Group"));
        if (n.trimmed().isEmpty()) return;
        auto* ws = Workspace::instance();
        const auto pal = Workspace::palette();
        t->setGroupId(ws->addGroup(t->spaceId(), n.trimmed(), pal[ws->groups(t->spaceId()).size() % pal.size()]).id);
        scheduleRebuild();
    });
    QMenu* groups = m.addMenu(tr("Move to Group"));
    groups->addAction(tr("No Group"), [this, t] { t->setGroupId({}); scheduleRebuild(); });
    for (const auto& g : ws->groups(t->spaceId()))
        groups->addAction(Theme::letterIcon(" ", g.color, 12), g.name, [this, t, gid = g.id] { t->setGroupId(gid); scheduleRebuild(); });
    groups->addSeparator();
    groups->addAction(tr("New Group…"), [this, t] {
        const QString n = CustomModalDialog::getText(this, tr("New Tab Group"), tr("Name"));
        if (n.isEmpty()) return;
        const auto pal = Workspace::palette();
        t->setGroupId(Workspace::instance()->addGroup(t->spaceId(), n, pal[Workspace::instance()->groups(t->spaceId()).size() % pal.size()]).id);
    });
    QMenu* spaces = m.addMenu(tr("Move to Space"));
    for (const auto& s : ws->spaces()) {
        if (s.id == t->spaceId()) continue;
        spaces->addAction(Theme::letterIcon(QString(), s.color, 14), s.name, [this, t, s] {
            if (t->profileId() != s.profileId) {
                // Different profile = different cookie jar: reopen there instead of moving the page.
                const QUrl u = t->url();
                closeTab(t);
                auto* nt = new BrowserTab(s.id, s.profileId, u, false, m_stack);
                addTab(nt, false);
            } else {
                if (auto* sv = splitFor(t->spaceId()); sv && sv->contains(t)) { sv->removeTab(t); m_stack->addWidget(t); }
                const bool wasActive = t == m_active;
                t->setSpaceId(s.id);
                t->setGroupId({});
                t->setPinId({});
                t->deactivate();
                if (wasActive) { m_active = nullptr; showCurrent(); }
            }
            scheduleRebuild();
        });
    }
    if (m_active && m_active != t) m.addAction(tr("Split with Current Tab"), [this, t] { splitAdd(t); });
    m.addSeparator();
    m.addAction(tr("Close Tab"), [this, t] { closeTab(t); });
    m.addAction(tr("Close Other Tabs"), [this, t] {
        for (auto* x : spaceTabs(t->spaceId())) if (x != t && x->pinId().isEmpty()) closeTab(x);
    });
    m.exec(pos);
}

// ============================================================ messages
void MainWindow::handleWebMessage(BrowserTab* tab, const QJsonObject& msg) {
    const QString type = msg.value("type").toString();
    if (type == "peek") {
        peek(tab, QUrl(msg.value("url").toString()));
    } else if (type == "media") {
        m_mediaCtl->onState(tab, msg.value("state").toObject());
    } else if (type == "hide-pick") {
        const QString host = SiteStore::hostKey(tab->url()), sel = msg.value("selector").toString();
        SiteStore::instance()->addHideRule(host, sel);
        m_undo.push_back({0, host, sel, {}, QDateTime::currentMSecsSinceEpoch()});
        while (m_undo.size() > 30) m_undo.removeFirst();
    } else if (type == "hide-undo") {
        const QString host = SiteStore::hostKey(tab->url());
        SiteStore::instance()->undoLastHideRule(host);
        for (int i = int(m_undo.size()) - 1; i >= 0; --i) if (m_undo[i].kind == 0 && m_undo[i].host == host) { m_undo.removeAt(i); break; }
    } else if (type == "zoom") {               // Ctrl+wheel / pinch inside the page
        if (tab == m_active) zoomStep(msg.value("dir").toInt() > 0 ? 1 : -1, true);
    } else if (type == "scroll") {
        const double p = std::clamp(msg.value("p").toDouble(), 0.0, 1.0);
        tab->setScrollProgress(p);
        m_sidebar->setTabProgress(tab->id(), p);
    } else if (type == "crx-install") {         // Chrome Web Store "Add to Chrome"
        const QString id = CrxInstaller::idFromStoreText(msg.value("id").toString());
        if (!id.isEmpty()) installFromWebStore(id, tab->view());
    } else if (type == "open-bg") {            // middle-click / Ctrl+click: lazy background tab, no renderer until shown
        const QUrl u(msg.value("url").toString());
        if (u.isValid() && u.scheme().startsWith("http")) {
            if (tab->isPrivate()) { auto* t = new BrowserTab(tab->spaceId(), tab->profileId(), u, true, m_stack); addTab(t, false); }
            else { auto* t = newTab(u, false); if (t->spaceId() == tab->spaceId()) t->setGroupId(tab->groupId()); }
        }
    } else if (type == "pw-form") {
        if (tab == m_active) offerFill(tab);
    } else if (type == "pw-submit") {
        offerSave(tab, msg.value("user").toString(), msg.value("pass").toString());
    } else if (type == "hide-done") {
        const int n = SiteStore::instance()->hideRules(SiteStore::hostKey(tab->url())).size();
        if (n) toast(tr("%n element(s) hidden on this site · Ctrl+Shift+U restores", nullptr, n));
    } else if (type == "markdown-link") {
        m_markdownHints.insert(tab, QUrl(msg.value("url").toString()));
    } else if (type == "page-lang") {
        const QString lang = msg.value("lang").toString().left(2);
        m_pageLang.insert(tab, lang);
        maybeAutoTranslate(tab, lang);
        if (tab == m_active) updateZoomBadge();          // shows / hides the Translate button
    }
}

// ============================================================ spaces
void MainWindow::switchSpace(const QString& spaceId) {
    auto* ws = Workspace::instance();
    Theme::instance()->setAccent(ws->space(spaceId).color);
    if (m_extBar && !s_privateWindow) m_extBar->setProfile(ws->space(spaceId).profileId);
    applyProfileTint();
    if (m_active && m_active->spaceId() != spaceId) {
        if (auto* sv = splitFor(m_active->spaceId()); sv && sv->contains(m_active))
            for (auto* x : sv->tabs()) x->deactivate();
        else m_active->deactivate();
        m_active = nullptr;
    }
    showCurrent();
}

void MainWindow::showCurrent() {
    const QString spaceId = Workspace::instance()->currentSpaceId();
    BrowserTab* t = tabById(m_activeBySpace.value(spaceId));
    if (!t || t->spaceId() != spaceId) {
        const auto list = spaceTabs(spaceId);
        t = list.isEmpty() ? nullptr : list.first();
    }
    if (t) { activateTab(t); return; }
    m_active = nullptr;
    m_stack->setCurrentWidget(m_empty);
    m_omnibox->setCurrentUrl({});
    setWindowTitle("Atlas");
    updateNavState();
    scheduleRebuild();
}

// Throttle, never debounce: restarting the timer on every title / favicon / audio change could starve it while a page
// loads, so new tabs never reached the sidebar. The first request arms a 16 ms timer; everything until it fires is
// folded into that one rebuild (one frame later, so a tab added by Ctrl+N / Ctrl+T / middle-click shows at once).
void MainWindow::scheduleRebuild() { if (!m_rebuildTimer.isActive()) m_rebuildTimer.start(); }

void MainWindow::rebuildChrome() {
    m_rebuildTimer.stop();
    if (!m_restoring && !s_ephemeral) m_saveSoon.start();
    refreshSidebarTabs();
    refreshTopTabBar();
}

void MainWindow::refreshSidebarTabs() {
    m_sidebar->rebuild(currentTabs(), m_active);
    if (m_zen && m_zenDomain) {
        QString host = m_active ? m_active->url().host() : QString();
        if (host.startsWith("www.")) host = host.mid(4);
        m_zenDomain->setText(host.isEmpty() ? (m_active ? m_active->title() : tr("Search or type URL")) : host);
    }
}

void MainWindow::refreshTopTabBar() {
    relayoutHeader();                                    // New Tab button: tabs-on-top only
    if (!m_topTabsMode) {                // sidebar layout: the strip is hidden, keep it empty so nothing lingers
        if (m_topTabs->count()) { QSignalBlocker b(m_topTabs); while (m_topTabs->count()) m_topTabs->removeTab(0); }
        while (auto* item = m_topPins->takeAt(0)) { if (auto* w = item->widget()) { w->hide(); w->deleteLater(); } delete item; }
        return;
    }
    const auto tabs = currentTabs();
    auto* th = Theme::instance();
    // Pinned favourites: one favicon-only tile per site, far left, never repeated in the tab strip.
    QList<Pin> favs;
    {
        QSet<QString> seen;
        for (const auto& f : Workspace::instance()->favorites(Workspace::instance()->currentSpaceId())) {
            const QUrl u(f.url);
            const QString key = u.host().remove(QStringLiteral("www.")).toLower() + u.path();
            if (seen.contains(key)) continue;
            seen.insert(key);
            favs << f;
        }
    }
    QSet<QString> favIds;
    for (const auto& f : Workspace::instance()->favorites(Workspace::instance()->currentSpaceId())) favIds.insert(f.id);
    {
        QSignalBlocker b(m_topTabs);
        while (m_topTabs->count()) m_topTabs->removeTab(0);
        for (auto* t : tabs) {
            if (!t->pinId().isEmpty() && favIds.contains(t->pinId())) continue;   // already a pinned favicon tile
            const QIcon ic = !t->icon().isNull() ? t->icon()
                             : t->isBlank() ? th->glyph(Theme::Globe, 16, th->muted()) : FaviconCache::instance()->icon(t->url());
            const int i = m_topTabs->addTab(ic, t->title());
            m_topTabs->setTabData(i, t->id());
            m_topTabs->setTabToolTip(i, t->url().toString());
            WebView* v = t->view();
            if (t->isPlayingAudio() || (v && v->isMuted())) {            // [favicon + title + audio mute + x]
                auto* mb = new QToolButton(m_topTabs);
                mb->setObjectName("Chrome");
                mb->setAutoRaise(true);
                mb->setFixedSize(20, 20);
                mb->setIconSize({13, 13});
                mb->setFocusPolicy(Qt::NoFocus);
                mb->setIcon(th->glyph(v && v->isMuted() ? Theme::Mute : Theme::Volume, 13, th->text2()));
                mb->setAccessibleName(v && v->isMuted() ? tr("Unmute tab") : tr("Mute tab (Ctrl+M)"));
                QPointer<BrowserTab> tp(t);
                connect(mb, &QToolButton::clicked, this, [this, tp] {
                    if (tp && tp->view()) { tp->view()->setMuted(!tp->view()->isMuted()); scheduleRebuild(); }
                });
                m_topTabs->setTabButton(i, QTabBar::LeftSide, mb);
            }
            {   // Atlas's close glyph, sized and coloured like the rest of the chrome
                auto* cb = new QToolButton(m_topTabs);
                cb->setObjectName("Chrome");
                cb->setAutoRaise(true);
                cb->setFixedSize(18, 18);
                cb->setIconSize({10, 10});
                cb->setFocusPolicy(Qt::NoFocus);
                cb->setCursor(Qt::PointingHandCursor);
                cb->setIcon(th->glyph(Theme::Close, 10, th->text2()));
                cb->setToolTip(tr("Close tab (Ctrl+W)"));
                cb->setAccessibleName(tr("Close tab"));
                const QString tid = t->id();
                connect(cb, &QToolButton::clicked, this, [this, tid] { closeTab(tabById(tid)); });
                m_topTabs->setTabButton(i, QTabBar::RightSide, cb);
            }
            if (t == m_active) m_topTabs->setCurrentIndex(i);
        }
    }
    while (auto* item = m_topPins->takeAt(0)) { if (auto* w = item->widget()) { w->hide(); w->deleteLater(); } delete item; }
    for (const auto& p : favs) {
        auto* b = new QToolButton(m_topBar);
        b->setObjectName("PinnedTab");
        b->setIcon(FaviconCache::instance()->icon(QUrl(p.url), 16));
        b->setIconSize({16, 16});
        b->setToolTip(p.title);
        b->setFixedSize(34, 30);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCheckable(true);
        b->setChecked(m_active && m_active->pinId() == p.id);
        connect(b, &QToolButton::clicked, this, [this, id = p.id] { openPin(id, false); });
        m_topPins->addWidget(b);
    }
    if (!favs.isEmpty()) {          // hairline between the pinned favicon tabs and the regular tabs
        auto* sep = new QFrame(m_topBar);
        sep->setObjectName("HeaderDivider");
        sep->setFixedSize(1, 18);
        m_topPins->addSpacing(4);
        m_topPins->addWidget(sep);
        m_topPins->addSpacing(4);
    }
    auto* menu = new QMenu(m_topSpaceBtn);
    for (const auto& s : Workspace::instance()->spaces())
        menu->addAction(Theme::letterIcon(QString(), s.color, 14), s.name,
                        [id = s.id] { Workspace::instance()->setCurrentSpace(id); });
    menu->addSeparator();
    menu->addAction(tr("New Space…"), [] { Commands::instance()->run("new space"); });
    delete m_topSpaceBtn->menu();
    m_topSpaceBtn->setMenu(menu);
    m_topSpaceBtn->setText(Workspace::instance()->currentSpace().name + "  ▾");
}

void MainWindow::updateNavState() {
    WebView* v = activeView();
    m_sidebar->setNavState(v && v->canGoBack(), v && v->canGoForward());
    if (m_hBack) { m_hBack->setEnabled(v && v->canGoBack()); m_hForward->setEnabled(v && v->canGoForward()); }
}

// Ctrl+S toggles Expanded <-> Compact (compact-sidebar command); Ctrl+Alt+S / the header button hides the sidebar.
// Ctrl+Alt+S / the header sidebar button: show <-> hide. While hidden, one expand button floats in the top-left corner.
void MainWindow::toggleSidebarFold() {
    if (m_topTabsMode) { setTopTabs(false); return; }
    setSidebarDrawer(!m_drawer);
}

void MainWindow::setSidebarDrawer(bool hidden) {
    const bool changed = m_drawer != hidden;
    m_drawer = hidden;
    Database::setSetting("ui.sidebarMode", hidden ? 2 : 0);
    if (changed && isVisible() && !m_topTabsMode && !isFullScreen()) { animateSidebar(!hidden); scheduleRebuild(); return; }
    applyShellLayout();
    scheduleRebuild();
}

// 160ms OutCubic slide between the expanded width (248px, or 52px for the icon rail) and 0px.
void MainWindow::animateSidebar(bool show) {
    if (!m_sidebarAnim) {
        m_sidebarAnim = new QVariantAnimation(this);
        m_sidebarAnim->setDuration(160);
        m_sidebarAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_sidebarAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            m_sidebar->setFixedWidth(v.toInt());
        });
    }
    m_sidebarAnim->stop();
    disconnect(m_sidebarAnim, &QVariantAnimation::finished, this, nullptr);
    hideFloatDrawer();
    const int full = m_rail ? Sidebar::kCompactWidth : sidebarWidthFor(width(), m_customSidebar);
    if (show) {
        applyShellLayout();                  // makes the sidebar visible at its full width...
        m_sidebar->setFixedWidth(0);         // ...then grows it from 0
        m_sidebarAnim->setStartValue(0);
        m_sidebarAnim->setEndValue(full);
        connect(m_sidebarAnim, &QVariantAnimation::finished, this, [this] { applySidebarWidth(); m_sidebar->setMode(m_sidebar->mode()); });
    } else {
        m_sidebarAnim->setStartValue(m_sidebar->isVisible() ? m_sidebar->width() : 0);
        m_sidebarAnim->setEndValue(0);
        m_grip->hide();
        connect(m_sidebarAnim, &QVariantAnimation::finished, this, [this] { applyShellLayout(); });
    }
    m_sidebarAnim->start();
}

// One place decides every margin and which chrome is visible, so no state combination can leave a dead strip.
void MainWindow::applyShellLayout() {
    hideFloatDrawer();
    const bool fs = m_pageFullscreen || m_userFullscreen || isFullScreen();
    const bool side = !m_topTabsMode && !m_drawer;
    int l = 0, t = 6, r = 6, b = 6;                      // 6px inset around the floating page card; the sidebar supplies the left side
    const bool edge = Database::setting("ui.edgeToEdge", false).toBool();   // Settings › Appearance: Card vs Edge-to-Edge
    if (fs) l = t = r = b = 0;
    else if (edge) { l = 0; t = 0; r = 0; b = 0; }
    else if (m_topTabsMode) { l = 6; t = 4; }
    else if (m_drawer) l = 6;
    m_hbox->setContentsMargins(l, t, r, b);
    if (m_contentFrame->property("edge").toBool() != (edge || fs)) {
        m_contentFrame->setProperty("edge", edge || fs);
        m_contentFrame->style()->unpolish(m_contentFrame);
        m_contentFrame->style()->polish(m_contentFrame);
        m_contentFrame->update();
    }
    if (m_ai) m_ai->setVisible(!fs && !m_zen && m_ai->property("open").toBool());
    m_sidebar->setMode(m_rail && side ? Sidebar::Mode::Compact : Sidebar::Mode::Expanded);
    // m_drawer is the single source of truth for Ctrl+S: while collapsed the docked sidebar stays hidden at 0px and
    // nothing (resize, rebuild, mode change) may bring it back until Ctrl+S again or the 8px left-edge hover drawer.
    m_sidebar->setVisible(!fs && side);
    m_topBar->setVisible(!fs && m_topTabsMode);
    m_grip->setVisible(!fs && side);
    placeMedia();
    m_header->setVisible(!fs);
    if (!fs && m_drawer && !m_topTabsMode && isActiveWindow()) m_drawerTimer.start(); else m_drawerTimer.stop();
    applySidebarWidth();
    if (fs) m_fsTimer.start(); else { m_fsTimer.stop(); if (m_fsPill) m_fsPill->hide(); }
}

// ---- Auto-hide hover drawer: with the sidebar hidden (Ctrl+S) the cursor touching the left window edge slides the
// sidebar out as a floating card; it folds away when the cursor leaves it.
void MainWindow::pollDrawer() {
    if (!m_drawer || m_topTabsMode) { m_drawerTimer.stop(); hideFloatDrawer(); return; }
    if (!isActiveWindow() && !(m_drawerHost && m_drawerHost->isVisible())) { m_drawerTimer.stop(); return; }   // restarts on activation
    if (!m_drawer || m_topTabsMode || isMinimized() || !isVisible()) return;
    const QPoint c = QCursor::pos();
    const QRect win(mapToGlobal(QPoint(0, 0)), size());
    if (!m_drawerHost || !m_drawerHost->isVisible()) {
        if (!isActiveWindow() || QApplication::activePopupWidget() || QApplication::mouseButtons() != Qt::NoButton) return;
        const int hy = m_header && m_header->isVisible() ? m_header->height() : 0;
        const QRect edge(win.left(), win.top() + hy + 4, 8, win.height() - hy - 12);
        if (edge.contains(c)) showFloatDrawer();
        return;
    }
    if (QApplication::activePopupWidget() || QApplication::activeModalWidget() || m_palette->isVisible()) return;   // keep open under menus/dialogs
    if (QApplication::mouseButtons() != Qt::NoButton) return;                                                  // don't fold mid-drag
    if (m_sidebar->focusWidget() && m_sidebar->focusWidget()->inherits("QLineEdit")) return;   // typing in the drawer
    if (!m_drawerHost->frameGeometry().adjusted(-4, -4, 24, 4).contains(c)) hideFloatDrawer();
}

void MainWindow::showFloatDrawer() {
    if (!m_drawer || m_topTabsMode) return;               // expanded sidebar: the left edge does nothing
    if (m_drawerHost && m_drawerHost->isVisible()) return;
    if (!m_drawerHost) {
        m_drawerHost = new QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        m_drawerHost->setAttribute(Qt::WA_TranslucentBackground);
        m_drawerHost->setObjectName("DrawerHost");
        auto* l = new QVBoxLayout(m_drawerHost);
        l->setContentsMargins(10, 10, 22, 14);            // room for the shadow
        auto* card = new QFrame(m_drawerHost);
        card->setObjectName("DrawerCard");
        card->setFrameShape(QFrame::NoFrame);
        FloatCard::paintCardBehind(m_drawerHost, card, 14,
                                   Theme::instance()->dark() ? QColor("#1B1D22") : QColor(250, 250, 251, 245));
        auto* cl = new QVBoxLayout(card);
        cl->setContentsMargins(0, 8, 0, 8);
        cl->setObjectName("DrawerCardLayout");
        l->addWidget(card);
    }
    auto* cl = m_drawerHost->findChild<QFrame*>("DrawerCard")->layout();
    m_hbox->removeWidget(m_sidebar);
    m_sidebar->setParent(m_drawerHost->findChild<QFrame*>("DrawerCard"));
    cl->addWidget(m_sidebar);
    m_sidebar->setAttribute(Qt::WA_StyledBackground, false);
    m_sidebar->show();
    const int hy = m_header && m_header->isVisible() ? m_header->height() : 0;
    const QPoint topLeft = mapToGlobal(QPoint(0, hy));
    const int h = height() - hy - 16;
    m_drawerHost->setFixedHeight(h + 24);
    m_drawerHost->adjustSize();
    const int w = m_sidebar->width() + 32;
    m_drawerHost->setGeometry(topLeft.x() - 2, topLeft.y() + 2, w, h + 24);
    // slide in: animate the host's x from fully off-screen
    m_drawerHost->show();
    auto* an = new QPropertyAnimation(m_drawerHost, "pos", m_drawerHost);
    an->setDuration(160);
    an->setEasingCurve(QEasingCurve::OutCubic);
    an->setStartValue(QPoint(topLeft.x() - w, topLeft.y() + 2));
    an->setEndValue(QPoint(topLeft.x() - 2, topLeft.y() + 2));
    an->start(QAbstractAnimation::DeleteWhenStopped);
    scheduleRebuild();
}

void MainWindow::hideFloatDrawer() {
    if (!m_drawerHost) return;
    auto* card = m_drawerHost->findChild<QFrame*>("DrawerCard");
    if (m_sidebar->parentWidget() != card) return;          // sidebar is already home
    m_drawerHost->hide();
    m_drawerHost->findChild<QFrame*>("DrawerCard")->layout()->removeWidget(m_sidebar);
    m_sidebar->setParent(m_central);
    m_sidebar->setAttribute(Qt::WA_StyledBackground, true);
    m_hbox->insertWidget(0, m_sidebar);
    m_sidebar->hide();
}

void MainWindow::setRail(bool on) {
    const bool animate = m_rail != on && m_sidebar->isVisible() && !m_drawer && !m_topTabsMode && isVisible()
                         && m_sidebar->parentWidget() == m_central;
    const int from = m_sidebar->width();
    m_rail = on;
    Database::setSetting("ui.sidebarRail", on);
    if (on && m_drawer) { m_drawer = false; Database::setSetting("ui.sidebarMode", 0); }
    if (on && m_topTabsMode) { setTopTabs(false); return; }
    applyShellLayout();
    scheduleRebuild();
    if (!animate) return;
    // Expanded <-> Compact (Ctrl+Shift+S / Settings / tour): 160ms OutCubic width slide. The new mode is already
    // applied, and the compact painter centres icons on the live viewport width, so nothing clips mid-slide.
    const int to = on ? Sidebar::kCompactWidth : sidebarWidthFor(width(), m_customSidebar);
    if (!m_sidebarAnim) {
        m_sidebarAnim = new QVariantAnimation(this);
        m_sidebarAnim->setDuration(160);
        m_sidebarAnim->setEasingCurve(QEasingCurve::OutCubic);
        connect(m_sidebarAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_sidebar->setFixedWidth(v.toInt()); });
    }
    m_sidebarAnim->stop();
    disconnect(m_sidebarAnim, &QVariantAnimation::finished, this, nullptr);
    m_sidebar->setFixedWidth(from);
    m_sidebarAnim->setStartValue(from);
    m_sidebarAnim->setEndValue(to);
    connect(m_sidebarAnim, &QVariantAnimation::finished, this, [this] { applySidebarWidth(); m_sidebar->setMode(m_sidebar->mode()); });
    m_sidebarAnim->start();
}

// The media player lives in exactly one place: the sidebar footer card while the expanded sidebar is on screen, else
// the 28px pill in the header (tabs on top, 52px rail, hidden sidebar, Zen). Hidden when Mini Media Player is off.
void MainWindow::placeMedia() {
    // The media controller is a toolbar button in every layout (no sidebar card, nothing under the tabs);
    // the toolbar decides what fits.
    updateResourceIndicator();
    relayoutHeader();
}

void MainWindow::applyProfileTint() {
    const int i = Theme::profileTintIndex(Workspace::instance()->currentSpace().profileId);
    const auto tints = Theme::spaceTints();
    Theme::instance()->setTint(i >= 0 && i < tints.size() ? QColor(tints[i].hex) : QColor());
}

// One continuous drag from 420 px down to a single column of site icons. From 150 px up the sidebar keeps its full
// layout at the dragged width; below 120 px it becomes the icon column, which follows the cursor down to 56 px and
// settles at 56 px on release. Between 120 and 150 px the full layout holds at 150 px, so it never shows half a label.
void MainWindow::dragSidebarTo(int x) {
    if (m_drawer || m_topTabsMode) return;
    if (m_sidebarAnim) m_sidebarAnim->stop();
    x = std::clamp(x, Sidebar::kCompactWidth, kSidebarMax);
    const bool rail = x < 120;
    if (rail != m_rail) {
        m_rail = rail;
        m_sidebar->setMode(rail ? Sidebar::Mode::Compact : Sidebar::Mode::Expanded);
        scheduleRebuild();
    }
    if (rail) { m_sidebar->setFixedWidth(x); return; }
    m_customSidebar = std::max(x, kSidebarMin);
    m_sidebar->setExpandedWidth(m_customSidebar);
}

void MainWindow::endSidebarDrag() {
    if (m_rail) {
        Database::setSetting("ui.sidebarRail", true);
        if (m_sidebar->width() != Sidebar::kCompactWidth) {          // settle the icon column at 56 px
            if (!m_sidebarAnim) {
                m_sidebarAnim = new QVariantAnimation(this);
                m_sidebarAnim->setEasingCurve(QEasingCurve::OutCubic);
                connect(m_sidebarAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_sidebar->setFixedWidth(v.toInt()); });
            }
            m_sidebarAnim->stop();
            disconnect(m_sidebarAnim, &QVariantAnimation::finished, this, nullptr);
            m_sidebarAnim->setDuration(Theme::instance()->motion(140));
            m_sidebarAnim->setStartValue(m_sidebar->width());
            m_sidebarAnim->setEndValue(int(Sidebar::kCompactWidth));
            m_sidebarAnim->start();
        }
        return;
    }
    Database::setSetting("ui.sidebarRail", false);
    m_customSidebar = m_sidebar->expandedWidth();
    Database::setSetting("ui.sidebarWidth", m_customSidebar);
}

void MainWindow::applySidebarWidth() {
    if (!m_sidebar) return;
    // Mid-animation the animation owns the width; a resize event must not jump it back to the expanded size.
    if (m_sidebarAnim && m_sidebarAnim->state() == QAbstractAnimation::Running) return;
    m_sidebar->setExpandedWidth(sidebarWidthFor(width(), m_customSidebar));
    // Collapsed (Ctrl+S): keep the docked sidebar hidden; the floating hover drawer shows it on its own card.
    if (m_drawer && !m_topTabsMode && m_sidebar->parentWidget() == m_central && m_sidebar->isVisible()) m_sidebar->hide();
}

void MainWindow::syncOverlays() {
    if (m_winControls) m_winControls->sync();
}

void MainWindow::setTopTabs(bool on) {
    m_topTabsMode = on;
    Database::setSetting("ui.topTabs", on);
    m_topBar->setVisible(on);
    if (on && m_drawer) { m_drawer = false; Database::setSetting("ui.sidebarMode", 0); }
    m_sidebar->setTopTabsMode(on);
    applyShellLayout();                     // placeMedia(): header pill with tabs on top
    scheduleRebuild();
}

QRect MainWindow::contentGlobalRect() const {
    return QRect(m_contentFrame->mapToGlobal(QPoint(0, 0)), m_contentFrame->size());
}

void MainWindow::changeEvent(QEvent* e) {
    QWidget::changeEvent(e);
    if (e->type() == QEvent::ActivationChange && !isActiveWindow() && m_linkPill) m_linkPill->hide();
    // Hidden sidebar: the left-edge hover poll runs only while Atlas is the active window (or its drawer is open).
    if (e->type() == QEvent::ActivationChange) {
        const bool fs = m_pageFullscreen || m_userFullscreen;
        if (isActiveWindow() && m_drawer && !m_topTabsMode && !fs) { if (!m_drawerTimer.isActive()) m_drawerTimer.start(); }
        else if (!isActiveWindow() && !(m_drawerHost && m_drawerHost->isVisible())) m_drawerTimer.stop();
    }
    if (e->type() == QEvent::WindowStateChange) { applyShellLayout(); syncOverlays(); }
}

// ============================================================ split view
void MainWindow::splitAdd(BrowserTab* other) {
    if (!m_active) return;
    const QString spaceId = m_active->spaceId();
    SplitView* sv = splitFor(spaceId);
    if (!sv) {
        sv = new SplitView(m_stack);
        m_splits.insert(spaceId, sv);
        m_stack->addWidget(sv);
        connect(sv, &SplitView::focusedTabChanged, this, [this](BrowserTab* t) {
            if (!t) return;
            m_active = t;
            m_activeBySpace[t->spaceId()] = t->id();
            m_omnibox->setCurrentUrl(t->url());
            updateNavState();
            scheduleRebuild();
        });
        connect(sv, &SplitView::closePaneRequested, this, [this, spaceId](BrowserTab* t) { closeSplitPane(spaceId, t); });
        m_stack->removeWidget(m_active);
        sv->addTab(m_active);
    }
    if (sv->tabs().size() >= 4) { toast(tr("Split View holds up to four pages")); return; }
    if (!other) {
        // Prefer the next unsplit tab in this space, else a fresh tab.
        for (auto* t : spaceTabs(spaceId)) if (!sv->contains(t)) { other = t; break; }
        if (!other) other = newTab({}, false);
    }
    m_stack->removeWidget(other);
    sv->addTab(other);
    m_stack->setCurrentWidget(sv);
    activateTab(other);
    saveSplit(spaceId);
}

void MainWindow::closeSplitPane(const QString& spaceId, BrowserTab* t) {
    SplitView* sv = splitFor(spaceId);
    if (!sv || !t || !sv->contains(t)) return;
    if (sv->tabs().size() <= 2) {            // fewer than two panes would remain: leave split mode, keep the other page
        BrowserTab* keep = nullptr;
        for (auto* x : sv->tabs()) if (x != t) keep = x;
        if (keep) { m_active = keep; m_activeBySpace[spaceId] = keep->id(); }
        unsplitSpace(spaceId, keep);
        return;
    }
    sv->removeTab(t);
    t->setParent(m_stack); m_stack->addWidget(t); t->deactivate();
    saveSplit(spaceId);
    scheduleRebuild();
}

void MainWindow::unsplit() {
    unsplitSpace(Workspace::instance()->currentSpaceId(), m_active);
}

void MainWindow::unsplitSpace(const QString& spaceId, BrowserTab* keep, BrowserTab* closing) {
    SplitView* sv = m_splits.take(spaceId);
    if (!sv) return;
    if (keep == closing) keep = nullptr;
    for (auto* t : sv->releaseAll()) {
        t->setParent(m_stack);
        m_stack->addWidget(t);
        if (t != keep) t->deactivate();
    }
    m_stack->removeWidget(sv);
    sv->deleteLater();
    Workspace::instance()->setSplitJson(spaceId, {});
    if (closing) return;                         // closeTab() picks the next tab itself
    if (spaceId != Workspace::instance()->currentSpaceId()) return;   // another space: shown when the user goes there
    if (keep && m_tabs.contains(keep)) activateTab(keep); else showCurrent();
}

void MainWindow::saveSplit(const QString& spaceId) {
    SplitView* sv = splitFor(spaceId);
    QJsonArray ids;
    if (sv) for (auto* t : sv->tabs()) ids.push_back(t->id());
    Workspace::instance()->setSplitJson(spaceId, ids.isEmpty() ? QString()
        : QString::fromUtf8(QJsonDocument(QJsonObject{{"tabs", ids}}).toJson(QJsonDocument::Compact)));
}

void MainWindow::restoreSplit(const QString& spaceId) {
    const auto obj = QJsonDocument::fromJson(Workspace::instance()->space(spaceId).splitJson.toUtf8()).object();
    QList<BrowserTab*> list;
    for (const auto& v : obj.value("tabs").toArray()) if (auto* t = tabById(v.toString())) list.push_back(t);
    if (list.size() < 2) return;
    auto* sv = new SplitView(m_stack);
    m_splits.insert(spaceId, sv);
    m_stack->addWidget(sv);
    connect(sv, &SplitView::focusedTabChanged, this, [this](BrowserTab* t) {
        if (!t) return;
        m_active = t;
        m_activeBySpace[t->spaceId()] = t->id();
        m_omnibox->setCurrentUrl(t->url());
        updateNavState();
        scheduleRebuild();
    });
    connect(sv, &SplitView::closePaneRequested, this, [this, spaceId](BrowserTab* t) { closeSplitPane(spaceId, t); });
    for (auto* t : list) { m_stack->removeWidget(t); sv->addTab(t); }
    for (auto* t : list) t->deactivate();
}

void MainWindow::showSplitDropZone(const QString&) {
    if (!m_active) return;
    if (!m_dropZone) {
        auto* z = new SplitDropZone(this);
        z->onDrop = [this](const QString& id, bool left) {
            auto* t = tabById(id);
            if (!t || t == m_active) return;
            splitAdd(t);
            // Dropped on the left half: the new page takes the left pane (two panes swap; with more, it moves left).
            if (auto* sv = m_active ? splitFor(m_active->spaceId()) : nullptr; left && sv && sv->contains(t) && sv->tabs().size() == 2
                && sv->tabs().last() == t) sv->swapPanes(t);
        };
        m_dropZone = z;
    }
    m_dropZone->setGeometry(contentGlobalRect());
    m_dropZone->show();
}

// ============================================================ page tools
void MainWindow::toggleReader() {
    if (!m_active) return;
    if (m_active->readerShown()) { m_active->hideReader(); return; }
    WebView* v = m_active->view();
    if (!v || v->url().isEmpty()) return;
    QPointer<BrowserTab> t(m_active);
    toast(tr("Preparing reading mode…"));
    Reader::instance()->build(v, m_markdownHints.value(m_active), [this, t](const QString& html) {
        if (!t) return;
        if (html.isEmpty()) { toast(tr("Couldn't find an article on this page")); return; }
        t->showReader(html);
        m_toast->hide();
    });
}

void MainWindow::openFind() {
    WebView* v = activeView();
    if (!v) return;
    if (!m_find) m_find = new FindPill(this);
    m_find->openFor(v, contentGlobalRect());
}

void MainWindow::toggleExtensions() {
    if (m_extPop && m_extPop->isVisible()) { m_extPop->hide(); return; }
    if (m_extPop && m_extPop->justClosed()) return;
    if (!m_extPop) {
        m_extPop = new ExtensionsPopover(this);
        connect(m_extPop, &ExtensionsPopover::openUrl, this, [this](const QUrl& u) { newTab(u, true); });
        connect(m_extPop, &ExtensionsPopover::loadUnpacked, this, [this] { Commands::instance()->run("load unpacked"); });
        connect(m_extPop, &ExtensionsPopover::installFromStore, this, [this] { Commands::instance()->run("install extension"); });
        // Same popup host as the toolbar buttons: anchored, sized to the page, chrome.tabs.query({active}) -> this tab.
        connect(m_extPop, &ExtensionsPopover::openPopup, this, [this](const QUrl& u) {
            QWidget* a = anchorFor(m_hExt);
            ExtensionPopupHost::open(m_active ? m_active->profileId() : Workspace::instance()->currentSpace().profileId, u,
                                     QRect(a->mapToGlobal(QPoint(0, 0)), a->size()), this);
        });
    }
    const QPoint at = anchorFor(m_hExt)->mapToGlobal(QPoint(anchorFor(m_hExt)->width(), anchorFor(m_hExt)->height()));
    if (activeView()) m_extPop->openFor(activeView(), at);
    else m_extPop->openForProfile(Workspace::instance()->currentSpace().profileId, at);   // New Tab: no page needed
}

void MainWindow::refreshExtensionsPopover() {
    if (m_extPop) m_extPop->refresh();
}

void MainWindow::openBoosts() {
    WebView* v = activeView();
    if (!v || !m_active) return;
    if (!m_boosts) {
        m_boosts = new BoostsPopover(this);
        connect(m_boosts, &BoostsPopover::readerToggled, this, [this](bool on) {
            if (m_active && on != m_active->readerShown()) toggleReader();
        });
        connect(m_boosts, &BoostsPopover::zapRequested, this, [this] { startHidePicker(); });
        connect(m_boosts, &BoostsPopover::manageRequested, this, [this] { openSettings(); });
        connect(m_boosts, &BoostsPopover::shieldToggled, this, [this](const QString&, bool on) {
            if (!m_active) return;
            const QString h = m_active->url().host().toLower();
            AdBlocker::instance()->setSiteAllowed(h, !on);
            toast(on ? tr("Ad & Tracker Shield on for %1").arg(h) : tr("Ad & Tracker Shield off for %1").arg(h));
            if (auto* view = activeView()) view->reload();
        });
    }
    if (m_boosts->isVisible()) { m_boosts->hide(); return; }
    if (m_boosts->justClosed()) return;      // the click that dismissed it was on the sliders button: stay closed
    const QString host = SiteStore::hostKey(m_active->url());
    const QPoint anchor = anchorFor(m_hBoosts)->mapToGlobal(QPoint(0, anchorFor(m_hBoosts)->height()));   // openFor() adds the 6px gap
    m_boosts->openFor(host, m_active->readerShown(), anchor, v->blockedCount(),
                      !AdBlocker::instance()->isSiteAllowed(m_active->url().host().toLower()));
}

void MainWindow::startHidePicker() {
    WebView* v = activeView();
    if (!v) return;
    static const QString picker = resText(":/js/picker.js");
    v->executeScript(picker);
    v->focusPage();
}

// Ctrl+Shift+U: Hidden Elements manager popover (per-row restore with hover preview, Undo Last, Restore All).
void MainWindow::restoreHidden() {
    WebView* v = activeView();
    if (!m_active || !v || v->pageHost().isEmpty()) { toast(tr("Open a website first")); return; }
    if (!m_hiddenPop) {
        m_hiddenPop = new HiddenElementsPopover(this);
        connect(m_hiddenPop, &HiddenElementsPopover::restoreOne, this, [this](const QString& host, const QString& sel) {
            SiteStore::instance()->removeHideRule(host, sel);
            toast(tr("Element restored"));
        });
        connect(m_hiddenPop, &HiddenElementsPopover::restoreAll, this, [this](const QString& host) {
            const int n = int(SiteStore::instance()->hideRules(host).size());
            SiteStore::instance()->clearHideRules(host);
            toast(tr("Restored %n hidden element(s)", nullptr, n));
        });
        connect(m_hiddenPop, &HiddenElementsPopover::undoLast, this, [this](const QString& host) {
            for (int i = int(m_undo.size()) - 1; i >= 0; --i) if (m_undo[i].kind == 0 && m_undo[i].host == host) { m_undo.removeAt(i); break; }
            if (SiteStore::instance()->undoLastHideRule(host)) toast(tr("Restored the last hidden element"));
        });
    }
    if (m_hiddenPop->isVisible()) { m_hiddenPop->hide(); return; }
    if (m_hiddenPop->justClosed()) return;
    const QRect r = contentGlobalRect();
    m_hiddenPop->openFor(v, v->pageHost(), QPoint(r.right() - 12, r.top() + 6));
}

void MainWindow::editSiteCss() {
    WebView* v = activeView();
    if (!v || v->pageHost().isEmpty()) { toast(tr("Open a website first")); return; }
    CssEditorDialog d(v->pageHost(), v, this);
    d.exec();
}

void MainWindow::capture(const QString& mode) {
    WebView* v = activeView();
    if (!v || !v->isReady()) return;
    QPointer<WebView> vp(v);
    const QString name = QString("%1 %2.png").arg(v->pageHost().isEmpty() ? "Capture" : v->pageHost(),
                                                  QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm.ss"));
    auto finish = [this, name](const QString& json) {
        const auto o = QJsonDocument::fromJson(json.toUtf8()).object();
        const QByteArray png = QByteArray::fromBase64(o.value("data").toString().toLatin1());
        QImage img;
        if (png.isEmpty() || !img.loadFromData(png, "PNG")) { toast(tr("Capture failed")); return; }
        (new CaptureResult(img, name, this))->show();
    };
    if (mode == "visible") {
        v->callDevTools("Page.captureScreenshot", {{"format", "png"}}, finish);
        return;
    }
    if (mode == "full") {
        v->callDevTools("Page.getLayoutMetrics", {}, [vp, finish](const QString& json) {
            if (!vp) return;
            const auto o = QJsonDocument::fromJson(json.toUtf8()).object();
            const auto size = o.value("cssContentSize").toObject();
            const double w = size.value("width").toDouble(), h = std::min(size.value("height").toDouble(), 16000.0);
            vp->callDevTools("Page.captureScreenshot",
                             {{"format", "png"}, {"captureBeyondViewport", true},
                              {"clip", QJsonObject{{"x", 0}, {"y", 0}, {"width", w}, {"height", h}, {"scale", 1}}}},
                             finish);
        });
        return;
    }
    // region
    auto* sel = new RegionSelector(this);
    connect(sel, &RegionSelector::selected, this, [vp, finish](const QRect& r) {
        if (!vp) return;
        const double zoom = vp->zoom(), dpr = vp->devicePixelRatioF();
        vp->callDevTools("Page.getLayoutMetrics", {}, [vp, finish, r, zoom, dpr](const QString& json) {
            if (!vp) return;
            const auto vv = QJsonDocument::fromJson(json.toUtf8()).object().value("cssVisualViewport").toObject();
            const double px = vv.value("pageX").toDouble(), py = vv.value("pageY").toDouble();
            QJsonObject clip{{"x", px + r.x() / zoom}, {"y", py + r.y() / zoom},
                             {"width", r.width() / zoom}, {"height", r.height() / zoom}, {"scale", dpr * zoom}};
            vp->callDevTools("Page.captureScreenshot", {{"format", "png"}, {"clip", clip}}, finish);
        });
    });
    sel->start(QRect(v->mapToGlobal(QPoint(0, 0)), v->size()));
}

void MainWindow::togglePip() {
    if (m_pip) { m_pip->close(); return; }
    openPipFor(m_active);
}

void MainWindow::openPipFor(BrowserTab* t) {
    if (!t || !t->view() || m_pip) return;
    m_pip = new PipWindow(t);
    connect(m_pip, &PipWindow::closed, this, [this] { scheduleRebuild(); });
    m_pip->show();
    scheduleRebuild();
}

void MainWindow::zoomStep(int dir, bool quiet) {
    WebView* v = activeView();
    if (!v) return;
    static const double steps[] = {0.25, 0.33, 0.5, 0.67, 0.75, 0.8, 0.9, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0, 4.0, 5.0};
    const double z = v->zoom();
    double target = 1.0;
    if (dir > 0) { target = 5.0; for (double s : steps) if (s > z + 0.01) { target = s; break; } }
    else if (dir < 0) { target = 0.25; for (double s : steps) if (s < z - 0.01) target = s; }
    v->setManualZoom(target);           // saved per domain in zoom_prefs.json
    updateZoomBadge();
    if (!quiet) toast(tr("Zoom %1% · remembered for %2").arg(qRound(target * 100)).arg(v->pageHost()));
}

static QUrl translatedUrl(const QUrl& page) {
    QString tpl = Database::setting("translate.template", "https://translate.google.com/translate?sl=auto&tl={lang}&u={url}").toString();
    const QString lang = Database::setting("translate.target", QLocale().name().left(2)).toString();
    tpl.replace("{lang}", lang).replace("{url}", QString::fromUtf8(QUrl::toPercentEncoding(page.toString())));
    return QUrl(tpl);
}

void MainWindow::translatePage(bool always) {
    if (!m_active || m_active->url().isEmpty()) return;
    const QUrl u = m_active->url();
    if (always) {
        Database::exec("INSERT OR IGNORE INTO translate_rules(kind,value) VALUES('site',?)", {SiteStore::hostKey(u)});
        toast(tr("Pages on %1 will be translated automatically").arg(SiteStore::hostKey(u)));
    }
    if (u.host().contains("translate.goog") || u.host().contains("translate.google")) return;
    m_active->ensureView()->navigate(translatedUrl(u));
}

void MainWindow::maybeAutoTranslate(BrowserTab* tab, const QString& lang) {
    const QUrl u = tab->url();
    if (u.host().contains("translate.goog") || u.host().contains("translate.google")) return;
    const QString target = Database::setting("translate.target", QLocale().name().left(2)).toString();
    if (lang.isEmpty() || lang == target) return;
    const bool site = Database::scalar("SELECT 1 FROM translate_rules WHERE kind='site' AND value=?", {SiteStore::hostKey(u)}).isValid();
    const bool byLang = Database::scalar("SELECT 1 FROM translate_rules WHERE kind='lang' AND value=?", {lang}).isValid();
    if ((site || byLang) && tab->view()) tab->view()->navigate(translatedUrl(u));
}

void MainWindow::peek(BrowserTab* from, const QUrl& url) {
    if (m_peek) m_peek->dismiss();
    m_peek = new PeekWindow(this, from->profileId(), from->isPrivate());
    connect(m_peek, &PeekWindow::promote, this, [this, from](WebView* v) {
        auto* t = new BrowserTab(from ? from->spaceId() : Workspace::instance()->currentSpaceId(), v, m_stack);
        addTab(t, true);
    });
    m_peek->open(url, contentGlobalRect());
}

void MainWindow::runImport(const QString& what) {
    ImportReport rep;
    if (what == "arc") {
        QString path = ArcImporter::findSidebarFile();
        if (path.isEmpty())
            path = QFileDialog::getOpenFileName(this, tr("Locate Arc's StorableSidebar.json"), {}, "Arc data (*.json)");
        if (path.isEmpty()) return;
        rep = ArcImporter::importSidebar(path);
        const QString archive = QFileInfo(path).dir().filePath("StorableArchive.json");
        if (rep.error.isEmpty() && QFile::exists(archive)) rep.bookmarks += ArcImporter::importArchive(archive).bookmarks;
    } else {
        const auto b = what == "chrome" ? BrowserImporter::Chrome : what == "edge" ? BrowserImporter::Edge
                     : what == "brave" ? BrowserImporter::Brave : BrowserImporter::Firefox;
        if (!BrowserImporter::available(b)) { toast(tr("%1 data wasn't found on this PC").arg(BrowserImporter::name(b))); return; }
        rep = BrowserImporter::import(b, Workspace::instance()->currentSpaceId());
    }
    CustomModalDialog::info(this, tr("Import"), rep.summary());
    scheduleRebuild();
}

void MainWindow::openFirefoxOnboarding() {
    const auto det = FirefoxImporter::detect();
    if (!det.found) {
        CustomModalDialog::info(this, tr("Import from Firefox"), tr("No Firefox profile was found on this PC."));
        return;
    }
    auto* dlg = new FirefoxImportDialog(det, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg->card(), &FirefoxImportCard::importRequested, this,
            [this, det, card = dlg->card()](const FirefoxImporter::Options& opts) { runFirefoxImport(det, opts, card); });
    dlg->show();
}

// Shared by the first-run dialog and Settings > Import Data.
void MainWindow::runFirefoxImport(const FirefoxImporter::Detection& detIn, const FirefoxImporter::Options& opts,
                                  FirefoxImportCard* dlgRaw) {
    // The card may point at a different Firefox profile than the one detected at start-up.
    const FirefoxImporter::Detection det = (!opts.profilePath.isEmpty() && opts.profilePath != detIn.profilePath)
                                               ? FirefoxImporter::detect(opts.profilePath) : detIn;
    QPointer<FirefoxImportCard> dlg(dlgRaw);   // the dialog may be closed while we work
    {
        // A dedicated Space for the imported session, on the current profile.
        const QString profileId = !opts.targetProfileId.isEmpty() ? opts.targetProfileId : Workspace::instance()->currentSpace().profileId;
        const Space space = Workspace::instance()->addSpace(tr("Firefox"), FirefoxImporter::firefoxColor(), profileId);

        QList<FirefoxImporter::Cookie> cookies;
        QList<QList<QString>> sessions;
        auto progress = [dlg](const QString& s, int p) { if (dlg) dlg->setProgress(s, p); qApp->processEvents(); };
        ImportReport rep = FirefoxImporter::run(det, opts, space.id, cookies, sessions, progress);

        auto openSessionTabs = [this, space, sessions] {
            for (const auto& window : sessions)
                for (const QString& url : window) {
                    auto* t = new BrowserTab(space.id, Workspace::instance()->space(space.id).profileId,
                                             QUrl(url), false, m_stack);
                    addTab(t, false);
                }
        };

        auto finish = [this, dlg, rep, space](int cookiesAdded) {
            QStringList parts;
            if (rep.pins) parts << tr("%n pin(s)", nullptr, rep.pins);
            if (rep.bookmarks) parts << tr("%n bookmark(s)", nullptr, rep.bookmarks);
            if (rep.history) parts << tr("%n history entries", nullptr, rep.history);
            if (cookiesAdded) parts << tr("%n sign-in(s)", nullptr, cookiesAdded);
            if (rep.logins) parts << tr("%n password(s)", nullptr, rep.logins);
            QString summary = parts.isEmpty() ? tr("Nothing to import.") : tr("Imported ") + parts.join(", ") + ".";
            if (!rep.error.isEmpty()) summary += "  " + rep.error;
            if (dlg) dlg->importFinished(summary);
            Workspace::instance()->setCurrentSpace(space.id);
            scheduleRebuild();
        };

        if (opts.cookies && !cookies.isEmpty()) {
            // Prime the new Space's profile with cookies before its tabs load, so
            // sign-ins apply. A blank tab gives us a WebView on that profile.
            auto* primer = new BrowserTab(space.id, Workspace::instance()->space(space.id).profileId,
                                          QUrl(), false, m_stack);
            addTab(primer, false);
            WebView* v = primer->ensureView();
            auto inject = [v, cookies, openSessionTabs, finish] {
                FirefoxImporter::injectCookies(v, cookies, [openSessionTabs, finish](int n) {
                    openSessionTabs();
                    finish(n);
                });
            };
            if (v->isReady()) inject();
            else connect(v, &WebView::ready, this, inject, Qt::SingleShotConnection);
        } else {
            openSessionTabs();
            finish(0);
        }
    }
}

void MainWindow::openSettings() {
    SettingsDialog d(this);
    if (!m_settingsPage.isEmpty()) { d.openPage(m_settingsPage); m_settingsPage.clear(); }
    bool replayTour = false;
    int switchTo = -1;
    bool restart = false, checkUpdates = false, diagnostics = false;
    connect(&d, &SettingsDialog::modeSwitchRequested, this, [&switchTo](int e) { switchTo = e; });
    connect(&d, &SettingsDialog::restartRequested, this, [&restart] { restart = true; });
    connect(&d, &SettingsDialog::checkUpdatesRequested, this, [&checkUpdates] { checkUpdates = true; });
    connect(&d, &SettingsDialog::diagnosticsRequested, this, [&diagnostics] { diagnostics = true; });
    connect(&d, &SettingsDialog::replayTourRequested, this, [&replayTour] { replayTour = true; });
    connect(&d, &SettingsDialog::loadExtensionRequested, this, [this](const QString& dir) { loadExtensionDir(dir); });
    QList<QUrl> openAfter;
    connect(&d, &SettingsDialog::openUrlRequested, this, [&openAfter](const QUrl& u) { openAfter << u; });
    connect(&d, &SettingsDialog::layoutSettingsChanged, this, [this] { placeMedia(); });
    connect(&d, &SettingsDialog::firefoxImportRequested, this,
            [this](const FirefoxImporter::Options& o, FirefoxImportCard* card) {
                runFirefoxImport(FirefoxImporter::detect(), o, card);
            });
    d.exec();
    applyShortcutOverrides();
    applyShellLayout();
    for (auto* t : m_tabs) if (t->view()) t->view()->applyZoomPolicy();   // Auto-Fit may have been toggled
    updateZoomBadge();
    if (const bool top = Database::setting("ui.topTabs", false).toBool(); top != m_topTabsMode && !m_zen) setTopTabs(top);
    if (const bool rail = Database::setting("ui.sidebarRail", false).toBool(); rail != m_rail) setRail(rail);
    if (!m_zen) m_feeds->start();
    if (auto* st = qobject_cast<StartPage*>(m_empty)) st->update();
    for (auto* t : m_tabs) t->update();
    scheduleRebuild();
    if (replayTour) QTimer::singleShot(0, this, [this] { openWelcome(); });
    for (const QUrl& u : openAfter) newTab(u, true);
    if (switchTo >= 0) QTimer::singleShot(0, this, [this, switchTo] { requestEditionSwitch(switchTo); });
    if (restart) QTimer::singleShot(0, this, [this] { restartAtlas(); });
    if (checkUpdates && m_updates) m_updates->checkNow(true);
    if (diagnostics) QTimer::singleShot(0, this, [this] { openDiagnostics(); });
}

void MainWindow::suspendTick() {
    // "Close tabs you leave alone": regular (non-pinned) tabs untouched for 12h / 24h.
    if (const int hours = Database::setting("tabs.autoCloseHours", 0).toInt(); hours > 0) {
        const QDateTime old = QDateTime::currentDateTime().addSecs(-3600LL * hours);
        QList<BrowserTab*> stale;
        for (auto* t : m_tabs)
            if (t != m_active && t->pinId().isEmpty() && !t->isPlayingAudio() && !t->keepAwake()
                && !(m_pip && m_pip->tab() == t) && t->lastActive() < old) stale << t;
        for (auto* t : stale) closeTab(t);
    }
    // Smart tab sleeping: background tabs left alone for N minutes (Settings › General, default 15) save URL, title,
    // scroll position and a thumbnail, then release their whole ICoreWebView2Controller; a click wakes them on the
    // same page. Tabs playing audio, downloading, in Picture-in-Picture, in the visible split, pinned or marked
    // "keep awake" never sleep.
    const int minutes = Database::setting("tabs.suspendMinutes", 15).toInt();
    if (minutes <= 0) return;
    const QDateTime cutoff = QDateTime::currentDateTime().addSecs(-60 * minutes);
    bool any = false;
    for (auto* t : m_tabs) {
        if (t == m_active || !t->view() || t->keepAwake() || t->isPlayingAudio() || t->isSleeping()) continue;
        if (!t->pinId().isEmpty()) continue;
        if (m_pip && m_pip->tab() == t) continue;
        if (auto* sv = splitFor(t->spaceId()); sv && sv->contains(t)) continue;   // split panes stay live
        if (t->lastActive() < cutoff) any |= t->sleep();
    }
    if (any) scheduleRebuild();
}

// ============================================================ session
QList<MainWindow::SessionRow> MainWindow::sessionSnapshot() const {
    QList<SessionRow> rows;
    QSet<QString> seen;
    for (auto* t : m_tabs) {
        if (t->isPrivate() || t->url().isEmpty()) continue;
        if (seen.contains(t->id())) continue;              // one row per tab, whatever happened to the list
        seen.insert(t->id());
        rows.push_back({t->id(), t->spaceId(), t->groupId(), t->url().toString(), t->title(), t->keepAwake(),
                        m_activeBySpace.value(t->spaceId()) == t->id(), t->pinId()});
    }
    return rows;
}

void MainWindow::writeSession(const QList<SessionRow>& rows) {
    Database::transaction();
    Database::exec("DELETE FROM open_tabs");
    int pos = 0;
    for (const auto& r : rows)
        Database::exec("INSERT INTO open_tabs(id,space_id,group_id,url,title,position,keep_awake,active,pin_id)"
                       " VALUES(?,?,?,?,?,?,?,?,?)",
                       {r.id, r.spaceId, r.groupId, r.url, r.title, pos++, int(r.keepAwake), int(r.active), r.pinId});
    Database::commit();
}

void MainWindow::saveSession() {
    if (s_ephemeral) return;           // extra / private windows never overwrite the main window's session
    // Saves are asked for after every tab change (titles change many times while a page loads): only write when the
    // rows differ from the last write, so a busy page doesn't rewrite the table every second.
    const auto rows = sessionSnapshot();
    QByteArray sig;
    for (const auto& r : rows)
        sig += (r.id + '\x1f' + r.spaceId + '\x1f' + r.groupId + '\x1f' + r.url + '\x1f' + r.title + '\x1f' + r.pinId
                + QChar(r.keepAwake ? '1' : '0') + QChar(r.active ? '1' : '0') + '\x1e').toUtf8();
    const QByteArray hash = QCryptographicHash::hash(sig, QCryptographicHash::Sha1);
    if (hash != m_lastSessionHash) {
        writeSession(rows);
        m_lastSessionHash = hash;
    }
    for (auto it = m_splits.begin(); it != m_splits.end(); ++it) saveSplit(it.key());
}

void MainWindow::restoreSession() {
    // After a mode switch / update restart the session always comes back, whatever "restore tabs" says.
    const bool forced = Database::setting("session.forceRestore", false).toBool();
    if (forced) Database::exec("DELETE FROM settings WHERE key='session.forceRestore'");
    if (!forced && !Database::setting("tabs.restore", true).toBool()) return;
    m_restoring = true;
    auto q = Database::exec("SELECT id,space_id,group_id,url,title,keep_awake,active,pin_id FROM open_tabs ORDER BY position");
    QSet<QString> seen;
    for (auto* t : m_tabs) seen.insert(t->id());
    while (q.next()) {
        const Space s = Workspace::instance()->space(q.value(1).toString());
        if (s.id.isEmpty()) continue;
        const QString id = q.value(0).toString();
        if (id.isEmpty() || seen.contains(id) || QUrl(q.value(3).toString()).isEmpty()) continue;   // never the same tab twice
        seen.insert(id);
        auto* t = new BrowserTab(s.id, s.profileId, QUrl(q.value(3).toString()), false, m_stack);
        t->setId(q.value(0).toString());
        t->setGroupId(q.value(2).toString());
        t->setRestoredState(QUrl(q.value(3).toString()), q.value(4).toString());
        t->setKeepAwake(q.value(5).toBool());
        t->setPinId(q.value(7).toString());
        if (const QString ct = Database::setting("tabTitle." + t->id()).toString(); !ct.isEmpty()) t->setCustomTitle(ct);
        addTab(t, false);           // lazy: no WebView until it's shown
        if (q.value(6).toBool()) m_activeBySpace[s.id] = t->id();
    }
    for (const auto& s : Workspace::instance()->spaces()) restoreSplit(s.id);
    m_restoring = false;
}

void MainWindow::closeEvent(QCloseEvent* e) {
    saveSession();
    if (m_pip) m_pip->close();
    if (m_peek) m_peek->dismiss();
    m_palette->hide();
    QWidget::closeEvent(e);
    qApp->quit();
}

// ============================================================ quick entries
void MainWindow::onQuickEntry(const QuickEntry& e, bool inNewTab) {
    switch (e.kind) {
    case QuickEntry::Tab:
        activateTab(tabById(e.payload));
        break;
    case QuickEntry::Pin: {
        const Pin p = Workspace::instance()->pin(e.payload);
        if (p.spaceId != Workspace::instance()->currentSpaceId()) Workspace::instance()->setCurrentSpace(p.spaceId);
        openPin(e.payload, inNewTab);
        break;
    }
    case QuickEntry::Cmd: {
        // An action row runs its own C++ slot by id; only typed "> command args" text goes through the fuzzy matcher.
        for (const auto& c : Commands::instance()->all())
            if (!e.payload.isEmpty() && c.id == e.payload && c.title == e.title) { c.run(QString()); return; }
        if (Commands::instance()->run(e.title)) break;
        for (const auto& c : Commands::instance()->all())
            if (c.id == e.payload) { c.run(QString()); break; }
        break;
    }
    case QuickEntry::Space:
        Workspace::instance()->setCurrentSpace(e.payload);
        break;
    case QuickEntry::Closed: {
        const QUrl u(e.payload);
        m_closedUrls.removeAll(u);
        newTab(u, true);
        break;
    }
    case QuickEntry::Suggestion: {
        const auto r = Search::instance()->resolve(e.payload);
        const bool reuse = m_active && (m_active->url().isEmpty() || !inNewTab);
        openUrl(r.url, !reuse);
        break;
    }
    default: {
        const QUrl url(e.payload);
        if (!url.isValid() || url.isEmpty()) break;
        // Empty current tab gets reused; otherwise new tab when asked (Alt+Enter) or from the switcher.
        const bool reuse = m_active && (m_active->url().isEmpty() || !inNewTab);
        openUrl(url, !reuse);
        break;
    }
    }
}

void MainWindow::toast(const QString& text) {
    auto* th = Theme::instance();
    m_toast->setStyleSheet(QString("QLabel{background:%1;color:%2;border:1px solid %3;border-radius:10px;font-size:12px;}")
                               .arg(th->window().name(), th->text().name(), th->hairline().name(QColor::HexArgb)));
    m_toast->setText(text);
    m_toast->adjustSize();
    const QRect r = contentGlobalRect();
    m_toast->move(r.center().x() - m_toast->width() / 2, r.bottom() - m_toast->height() - 24);
    m_toast->show();
    m_toast->raise();
    m_toastTimer.start(2600);
}


// ============================================================ performance recording
// Ctrl+K › Record Performance: 30 s of the same frame probe CI uses, while the person uses Atlas as usual. The report
// goes to the Desktop as a short text file they can send, with each activity (resizing, typing, scrolling, dragging,
// clicking, idle) measured separately.
void MainWindow::recordPerformance() {
    if (m_perfProbe && m_perfProbe->running()) { toast(tr("Already recording")); return; }
    if (!m_perfProbe) m_perfProbe = new FrameProbe(this);
    m_perfProbe->setAutoLabels(true);
    m_perfTabSwitchMs.clear();
    m_perfLoads.clear();
    m_perfProbe->start();
    toast(tr("Recording performance for %1 seconds. Use Atlas the way that felt slow.").arg(m_perfRecordMs / 1000));
    // Page loads: every page (new ones too) reports how long it took and its own paint timing. No addresses are kept.
    auto watched = std::make_shared<QSet<WebView*>>();
    auto hook = std::make_shared<QTimer>();
    const auto scan = [this, watched] {
        for (QWidget* top : QApplication::topLevelWidgets())
            for (WebView* v : top->findChildren<WebView*>()) {
                if (watched->contains(v)) continue;
                watched->insert(v);
                auto clock = std::make_shared<QElapsedTimer>();
                connect(v, &WebView::loadingChanged, m_perfProbe.data(), [this, v, clock](bool loading) {
                    if (loading) { clock->start(); return; }
                    if (!clock->isValid()) return;
                    const qint64 ms = clock->elapsed();
                    clock->invalidate();
                    v->executeScript(QStringLiteral("(function(){var n=performance.getEntriesByType('navigation')[0]||{};"
                        "var f=(performance.getEntriesByName('first-contentful-paint')[0]||{}).startTime||0;"
                        "return Math.round(f)+' '+Math.round(n.loadEventStart||0);})()"),
                        [this, ms](const QString& json) {
                            const QStringList p = QString(json).remove('"').split(' ');
                            m_perfLoads << (p.size() == 2 ? tr("%1 ms until loaded (page drawn after %2 ms, load event at %3 ms)").arg(ms).arg(p[0], p[1])
                                                          : tr("%1 ms until loaded").arg(ms));
                        });
                });
            }
    };
    connect(hook.get(), &QTimer::timeout, this, scan);
    hook->start(500);
    scan();
    QTimer::singleShot(m_perfRecordMs, this, [this, hook] {
        hook->stop();
        if (!m_perfProbe) return;
        m_perfProbe->stop();
        // Graphics: what the page engine draws with, from WebGL (a software renderer means no graphics acceleration).
        WebView* probe = activeView();
        if (!probe) for (WebView* v : findChildren<WebView*>()) if (v->isReady()) { probe = v; break; }
        auto write = [this](const QString& gpu) {
            QStringList out;
            const auto line = [&out](const QString& s) { out << s; };
            line(QStringLiteral("Atlas %1 performance recording, %2").arg(QStringLiteral(SB_VERSION), QDateTime::currentDateTime().toString(Qt::ISODate)));
            line(QString());
            line(tr("COMPUTER"));
            const QString cpu = QSettings(QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"),
                                          QSettings::NativeFormat).value("ProcessorNameString").toString().trimmed();
            line(tr("  Processor: %1, %2 threads").arg(cpu.isEmpty() ? tr("unknown") : cpu).arg(QThread::idealThreadCount()));
            MEMORYSTATUSEX ms{sizeof(ms)};
            if (GlobalMemoryStatusEx(&ms))
                line(tr("  Memory: %1 GB, %2 GB free (%3% in use)").arg(ms.ullTotalPhys / 1073741824.0, 0, 'f', 1)
                         .arg(ms.ullAvailPhys / 1073741824.0, 0, 'f', 1).arg(ms.dwMemoryLoad));
            line(tr("  Graphics for pages: %1").arg(gpu));
            line(tr("  Window %1 x %2 at %3x scale, %4 mode").arg(width()).arg(height()).arg(devicePixelRatioF())
                     .arg(EditionPolicy::displayName(EditionManager::instance()->edition())));
            line(QString());
            line(tr("ATLAS"));
            if (!s_startupMarks.isEmpty())
                line(tr("  Launch: window ready %1 ms after Atlas started").arg(s_startupMarks.last().second - s_processStartMs));
            const auto mem = Engine::instance()->memoryBreakdown();
            int procs = 0;
            for (int n : mem.kinds) procs += n;
            AdaptivePerformance::instance()->sampleNow();
            line(tr("  Memory: Atlas %1 MB, pages %2 MB, engine %3 MB, %4 engine processes, %5 tabs open")
                     .arg(AdaptivePerformance::instance()->last().atlasMb).arg(mem.pagesBytes >> 20).arg(mem.engineBytes >> 20)
                     .arg(procs).arg(AdaptivePerformance::instance()->last().openTabs));
            QStringList exts;
            const QString profile = m_active ? m_active->profileId() : Workspace::instance()->currentSpace().profileId;
            for (const auto& e : Extensions::instance()->cached(profile)) if (e.enabled) exts << e.name;
            line(tr("  Extensions on: %1").arg(exts.isEmpty() ? tr("none") : exts.join(", ")));
            line(QString());
            line(tr("PAGE LOADS (%1)").arg(m_perfLoads.size()));
            for (const QString& l : m_perfLoads) line("  " + l);
            if (m_perfLoads.isEmpty()) line(tr("  none during the recording"));
            line(QString());
            line(tr("TAB SWITCHES (%1)").arg(m_perfTabSwitchMs.size()));
            if (!m_perfTabSwitchMs.isEmpty()) {
                QList<double> t = m_perfTabSwitchMs;
                std::sort(t.begin(), t.end());
                line(tr("  Atlas ready again after %1 ms typically, %2 ms at worst").arg(t[t.size() / 2], 0, 'f', 0).arg(t.last(), 0, 'f', 0));
            }
            line(QString());
            line(tr("WHAT YOU DID (Atlas's own work: scrolling, typing, resizing, clicking, idle)"));
            for (const QString& l : m_perfProbe->labels()) {
                line(QStringLiteral("  %1: %2").arg(l, m_perfProbe->summary(l)));
                line(tr("    most time in: %1").arg(m_perfProbe->topCosts(l, 4)));
            }
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
            const QString path = QDir(dir).filePath(QStringLiteral("Atlas performance %1.txt").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HHmm")));
            QFile f(path);
            const bool ok = f.open(QIODevice::WriteOnly | QIODevice::Text) && f.write(out.join('\n').toUtf8()) > 0;
            toast(ok ? tr("Saved \"%1\" on your Desktop").arg(QFileInfo(path).fileName()) : tr("Couldn't save the recording"));
        };
        if (!probe) { write(tr("unknown (no page open)")); return; }
        auto done = std::make_shared<bool>(false);
        probe->executeScript(QStringLiteral("(function(){try{var g=document.createElement('canvas').getContext('webgl');"
            "if(!g)return'no WebGL';var d=g.getExtension('WEBGL_debug_renderer_info');"
            "return d?g.getParameter(d.UNMASKED_RENDERER_WEBGL):g.getParameter(g.RENDERER);}catch(e){return'unknown';}})()"),
            [write, done](const QString& json) {
                if (*done) return;
                *done = true;
                QString r = QString(json).remove('"');
                const bool soft = r.contains("SwiftShader", Qt::CaseInsensitive) || r.contains("Basic Render", Qt::CaseInsensitive)
                                  || r.contains("WARP", Qt::CaseInsensitive) || r == "no WebGL";
                write(QStringLiteral("%1 (%2)").arg(soft ? tr("software, no graphics acceleration") : tr("graphics acceleration on"), r));
            });
        QTimer::singleShot(3000, this, [write, done] { if (!*done) { *done = true; write(tr("unknown (the page didn't answer)")); } });
    });
}

// ============================================================ fullscreen (F11 / Esc)
void MainWindow::setWindowFullscreen(bool on) {
    if (on == m_userFullscreen) return;
    m_userFullscreen = on;
    if (on) {
        if (!isFullScreen()) m_wasMaximized = isMaximized();
        FloatCard::closeAllPopovers();
        showFullScreen();
    } else if (!m_pageFullscreen) {
        if (m_wasMaximized) showMaximized(); else showNormal();
    }
    applyShellLayout();
    if (on) toast(tr("Fullscreen · press F11 or Esc to exit"));
}

// Leaves whichever fullscreen is active; the 36px header bar comes back via applyShellLayout().
bool MainWindow::exitFullscreenIfAny() {
    if (!m_pageFullscreen && !m_userFullscreen && !isFullScreen()) return false;
    if (m_pageFullscreen)
        if (auto* v = activeView()) v->executeScript("document.fullscreenElement&&document.exitFullscreen&&document.exitFullscreen()");
    m_pageFullscreen = false;
    m_userFullscreen = false;
    if (m_wasMaximized) showMaximized(); else showNormal();
    applyShellLayout();
    if (m_fsPill) m_fsPill->hide();
    return true;
}

// While fullscreen, touching the top 4px of the screen shows a top-centre "Exit Fullscreen (Esc)" pill.
void MainWindow::pollFullscreenPill() {
    if (!isFullScreen()) { if (m_fsPill) m_fsPill->hide(); m_fsTimer.stop(); return; }
    if (!m_fsPill) {
        auto* w = new QWidget(this, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        w->setAttribute(Qt::WA_TranslucentBackground);
        w->setAttribute(Qt::WA_ShowWithoutActivating);
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(6, 6, 6, 6);
        auto* b = new QPushButton(Theme::instance()->glyph(Theme::Fullscreen, 14), tr("  Exit Fullscreen (Esc)"), w);
        b->setObjectName("FsPill");
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFont(Theme::instance()->uiFont(13, QFont::Medium));
        b->setStyleSheet("QPushButton#FsPill{background:rgba(255,255,255,0.97);color:#111827;border:1px solid #E5E7EB;"
                         "border-radius:16px;padding:7px 16px;}QPushButton#FsPill:hover{background:#F3F4F6;}");
        connect(b, &QPushButton::clicked, this, [this] { exitFullscreenIfAny(); });
        l->addWidget(b);
        m_fsPill = w;
    }
    const QRect scr = screen() ? screen()->geometry() : frameGeometry();
    const QPoint c = QCursor::pos();
    if (!m_fsPill->isVisible()) {
        if (isActiveWindow() && scr.contains(c) && c.y() <= scr.top() + 4) {
            m_fsPill->adjustSize();
            m_fsPill->move(scr.center().x() - m_fsPill->width() / 2, scr.top() + 6);
            m_fsPill->show();
            m_fsPill->raise();
        }
    } else if (!m_fsPill->frameGeometry().adjusted(-48, -12, 48, 48).contains(c)) {
        m_fsPill->hide();
    }
}

// ============================================================ bookmarks popover
// Ctrl+Shift+B and the toolbar's bookmark button open the bookmarks popover; the star bookmarks the page. The sidebar
// keeps its own collapsible Bookmarks section (toggled from its header), reading the same store.
BookmarksPopover* MainWindow::bookmarksPopover() {
    // The popover bakes theme colours into its style sheets when it is built, so a light one reused after switching
    // to dark showed black text on the dark card. Build a fresh one whenever the theme differs from its own.
    const QString look = QStringLiteral("%1/%2").arg(Theme::instance()->dark()).arg(Theme::instance()->accent().name());
    if (m_bmPop && !m_bmPop->isVisible() && m_bmPop->property("atlasLook").toString() != look) {
        m_bmPop->deleteLater();
        m_bmPop = nullptr;
    }
    if (!m_bmPop) {
        m_bmPop = new BookmarksPopover(this);
        m_bmPop->currentUrl = [this] { return m_active ? m_active->url() : QUrl(); };
        m_bmPop->currentTitle = [this] { return m_active ? m_active->title() : QString(); };
        m_bmPop->openUrl = [this](const QUrl& u, bool inNewTab) { openUrl(u, inNewTab); };
        m_bmPop->openLibrary = [this] { openLibrary("bookmarks"); };
        connect(m_bmPop, &BookmarksPopover::bookmarksChanged, this, [this] { updateBookmarkStar(); scheduleRebuild(); });
        m_bmPop->setProperty("atlasLook", look);
    }
    return m_bmPop;
}

void MainWindow::toggleBookmarks() {
    auto* pop = bookmarksPopover();
    if (pop->isVisible() || pop->justClosed()) { pop->hide(); return; }
    QWidget* anchor = (m_hBookmarks && m_hBookmarks->isVisible()) ? static_cast<QWidget*>(m_hBookmarks) : anchorFor(m_hBookmarks);
    QRect a = anchor && anchor->isVisible() ? QRect(anchor->mapToGlobal(QPoint(0, 0)), anchor->size()) : QRect();
    if (!a.isValid()) a = QRect(contentGlobalRect().topRight() - QPoint(40, 0), QSize(28, 2));   // no button: top-right corner
    pop->openAt(a, QRect(mapToGlobal(QPoint(0, 0)), size()));
}

void MainWindow::bookmarkCurrentPage() {
    if (!m_active || m_active->url().isEmpty()) return;
    auto* pop = bookmarksPopover();
    if (pop->isVisible()) { pop->hide(); return; }
    QRect a = m_omnibox && m_omnibox->isVisible() ? m_omnibox->starGlobalRect() : QRect();
    if (!a.isValid()) a = QRect(contentGlobalRect().topRight() - QPoint(40, 0), QSize(28, 2));
    pop->openForCurrentPage(a, QRect(mapToGlobal(QPoint(0, 0)), size()));
    updateBookmarkStar();
}

void MainWindow::updateBookmarkStar() {
    if (!m_omnibox) return;
    const QUrl u = m_active ? m_active->url() : QUrl();
    m_omnibox->setBookmarked(!u.isEmpty() && !Workspace::instance()->bookmarkForUrl(m_active->spaceId(), u).id.isEmpty());
}

// ============================================================ Ctrl+Tab MRU switcher
void MainWindow::touchMru(BrowserTab* t) {
    for (int i = int(m_mru.size()) - 1; i >= 0; --i)
        if (!m_mru[i] || m_mru[i] == t) m_mru.removeAt(i);
    m_mru.prepend(t);
    while (m_mru.size() > 64) m_mru.removeLast();
}

void MainWindow::mruStep(int dir) {
    if (!m_switcher) {
        m_switcher = new TabSwitcher(this);
        connect(m_switcher, &TabSwitcher::chosen, this, [this](BrowserTab* t) { if (m_tabs.contains(t)) activateTab(t); });
    }
    if (m_switcher->isVisible()) { m_switcher->step(dir); return; }
    const QString sp = Workspace::instance()->currentSpaceId();
    QList<BrowserTab*> list;
    for (const auto& p : m_mru) if (p && p->spaceId() == sp && m_tabs.contains(p.data())) list << p.data();
    for (auto* t : currentTabs()) if (!list.contains(t)) list << t;
    if (list.size() < 2) return;
    const int start = dir > 0 ? 1 : int(list.size()) - 1;
    if (!(QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier)) { activateTab(list[start]); return; }   // from the palette
    m_switcher->open(list, start, frameGeometry());
}

// ============================================================ hold / right-click history on Back & Forward
void MainWindow::armHistoryHold(QToolButton* b, bool back) {
    auto* hold = new QTimer(b);
    hold->setSingleShot(true);
    hold->setInterval(450);
    connect(b, &QToolButton::pressed, hold, qOverload<>(&QTimer::start));
    connect(b, &QToolButton::released, hold, &QTimer::stop);
    connect(hold, &QTimer::timeout, this, [this, b, back] {
        b->setDown(false);                    // the release must not also navigate
        showHistoryMenu(b, back);
    });
    b->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(b, &QToolButton::customContextMenuRequested, this, [this, b, back] { showHistoryMenu(b, back); });
}

void MainWindow::showHistoryMenu(QToolButton* b, bool back) {
    WebView* v = activeView();
    if (!v || !v->isReady()) return;
    QPointer<WebView> vp(v);
    QPointer<QToolButton> bp(b);
    v->callDevTools("Page.getNavigationHistory", {}, [this, vp, bp, back](const QString& json) {
        // Leave the WebView2 completion handler before running the menu's nested event loop.
        QTimer::singleShot(0, this, [this, vp, bp, back, json] {
            if (!vp || !bp) return;
            const auto o = QJsonDocument::fromJson(json.toUtf8()).object();
            const int cur = o.value("currentIndex").toInt();
            const QJsonArray entries = o.value("entries").toArray();
            QMenu m;
            int n = 0;
            for (int i = back ? cur - 1 : cur + 1; (back ? i >= 0 : i < entries.size()) && n < 15; i += back ? -1 : 1, ++n) {
                const auto e = entries[i].toObject();
                const QString url = e.value("url").toString();
                const QString title = e.value("title").toString().isEmpty() ? url : e.value("title").toString();
                const int id = e.value("id").toInt();
                m.addAction(FaviconCache::instance()->icon(QUrl(url)), QFontMetrics(m.font()).elidedText(title, Qt::ElideRight, 320),
                            [vp, id] { if (vp) vp->callDevTools("Page.navigateToHistoryEntry", {{"entryId", id}}, [](const QString&) {}); });
            }
            if (!m.isEmpty()) m.exec(bp->mapToGlobal(QPoint(0, bp->height() + 4)));
        });
    });
}

// ============================================================ hovered link URL pill
void MainWindow::showLinkPill(const QString& text) {
    if (!m_linkPill) {
        m_linkPill = new QLabel(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
        m_linkPill->setAttribute(Qt::WA_ShowWithoutActivating);
        m_linkPill->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_linkPill->setObjectName("LinkPill");
    }
    if (text.isEmpty() || !isActiveWindow() || isMinimized()) { m_linkPill->hide(); return; }
    auto* th = Theme::instance();
    m_linkPill->setStyleSheet(QString("QLabel#LinkPill{background:%1;color:%2;border:1px solid %3;border-radius:8px;padding:4px 10px;}")
                                  .arg(th->surface().name(), th->text2().name(), th->hairline().name(QColor::HexArgb)));
    m_linkPill->setFont(th->uiFont(12));
    WebView* v = activeView();
    const QRect r = v ? QRect(v->mapToGlobal(QPoint(0, 0)), v->size()) : contentGlobalRect();
    m_linkPill->setText(QFontMetrics(m_linkPill->font()).elidedText(text, Qt::ElideMiddle, std::max(200, r.width() / 2)));
    m_linkPill->adjustSize();
    m_linkPill->move(r.left() + 10, r.bottom() - m_linkPill->height() - 10);
    m_linkPill->show();
    m_linkPill->raise();
}

// ============================================================ extensions (.crx / Chrome Web Store / unpacked)
// Loads an unpacked folder into the target view's profile (or the current Space's) and records it in the profile's
// extension registry, so it is restored on launch and gets a toolbar button.
void MainWindow::loadExtensionDir(const QString& dir, WebView* target) {
    const QString profileId = target ? target->profileId() : Workspace::instance()->currentSpace().profileId;
    if (s_privateWindow) { toast(tr("Extensions can't be added in a private window")); return; }
    QPointer<MainWindow> self(this);
    const QString manifestName = CrxInstaller::manifestName(dir);
    Extensions::instance()->install(profileId, dir, [self, manifestName](bool ok, const QString& name) {
        if (!self) return;
        if (!ok) { self->toast(tr("Couldn't load that extension: %1").arg(name)); return; }
        const QString shown = name.isEmpty() || name.startsWith("__MSG_") ? manifestName : name;
        self->toast(tr("%1 installed · it's in the toolbar").arg(shown.isEmpty() ? tr("Extension") : shown));
        self->refreshExtensionsPopover();
    });
}

void MainWindow::installCrxFile(const QString& path) {
    toast(tr("Installing extension…"));
    CrxInstaller::instance()->unpackFile(path, {}, [this](bool ok, const QString& r) {
        if (ok) loadExtensionDir(r); else toast(tr("Couldn't install the extension: %1").arg(r));
    });
}

// Chrome Web Store: fetch the CRX3 from the update service (redirects followed, Chrome User-Agent), strip the header,
// unpack to %LOCALAPPDATA%/Atlas/Extensions/<id>/ and load it into the requesting tab's profile.
void MainWindow::installFromWebStore(const QString& idOrUrl, WebView* target) {
    const QString id = CrxInstaller::idFromStoreText(idOrUrl);
    if (!id.isEmpty() && m_crxBusy.contains(id)) return;     // double click / download + click for the same id
    if (!id.isEmpty()) m_crxBusy.insert(id);
    toast(tr("Downloading extension from the Chrome Web Store…"));
    QPointer<WebView> view(target);
    QPointer<MainWindow> self(this);
    CrxInstaller::instance()->installFromStore(idOrUrl, Engine::instance()->runtimeVersion(), [self, view, id](bool ok, const QString& r) {
        if (!self) return;
        self->m_crxBusy.remove(id);
        if (ok) self->loadExtensionDir(r, view); else self->toast(tr("Couldn't install the extension: %1").arg(r));
    });
}

// ============================================================ default browser, welcome, downloads
void MainWindow::registerDefaultBrowser() {
    QString err;
    if (!DefaultBrowser::registerForCurrentUser(&err)) { CustomModalDialog::info(this, tr("Default Browser"), err); return; }
    toast(tr("Atlas is registered · choose it as your web browser in Windows Settings"));
    DefaultBrowser::openDefaultAppsSettings();
}

// The 4-step Atlas welcome tour (first run, and Settings › General › Replay Welcome Tour).
void MainWindow::openWelcome() {
    // Replay of the redesigned tour (welcome + two tour pages). Mode and appearance live in Settings, and importing
    // from another browser is in Settings > Import Data. The classic four-step OnboardingDialog stays in Atlas.exe.
    SetupFlow flow(SetupFlow::Purpose::ReplayTour, this);
    flow.exec();
    Database::setSetting("hasCompletedOnboarding", true);
    Database::setSetting("onboard.done", true);
    scheduleRebuild();
}

// Minimalistic: auto-hiding sidebar (0px, slides in from the left edge). Normal: always-visible 248px sidebar.
// Optimized: 52px icons-only rail, tabs sleep after 15 min, Ad & Tracker Shield on everywhere.
void MainWindow::applyAtlasMode(const QString& mode) {
    Database::setSetting("ui.atlasMode", mode);
    if (m_zen) setZenMode(false);
    if (m_topTabsMode) setTopTabs(false);
    if (mode == "minimal") {
        if (m_rail) setRail(false);
        setSidebarDrawer(true);
        if (Database::setting("tabs.suspendMinutes", 15).toInt() > 0) Database::setSetting("tabs.suspendMinutes", 25);
    } else if (mode == "normal") {
        m_customSidebar = 248;
        Database::setSetting("ui.sidebarWidth", 248);
        if (m_rail) setRail(false);
        setSidebarDrawer(false);
        applySidebarWidth();
        if (Database::setting("tabs.suspendMinutes", 15).toInt() > 0) Database::setSetting("tabs.suspendMinutes", 25);
    } else {                                                   // optimized (recommended)
        setSidebarDrawer(false);
        setRail(true);
        if (Database::setting("tabs.suspendMinutes", 15).toInt() > 0) Database::setSetting("tabs.suspendMinutes", 15);
        AdBlocker::instance()->setEnabled(true);
    }
    applyShellLayout();
    scheduleRebuild();
}

// "Import Selected" in the tour: everything lands in the current (Personal) workspace.
void MainWindow::runTourImport(QPointer<OnboardingDialog> dlg, const QList<OnboardingDialog::ImportChoice>& list) {
    const QString spaceId = Workspace::instance()->currentSpaceId();
    const QString profileId = Workspace::instance()->currentSpace().profileId;
    int bookmarks = 0, passwords = 0, step = 0;
    QStringList notes;
    for (const auto& c : list) {
        const int base = 100 * step++ / std::max<int>(1, int(list.size()));
        const int span = 100 / std::max<int>(1, int(list.size()));
        if (c.browserId == "firefox") {
            const auto det = FirefoxImporter::detect();
            if (!det.found) continue;
            FirefoxImporter::Options o;
            o.bookmarks = c.bookmarks || c.history;      // Firefox's places.sqlite carries both
            o.logins = c.passwords;
            o.sessions = c.tabs;
            o.cookies = false;
            o.targetProfileId = profileId;
            QList<FirefoxImporter::Cookie> cookies;
            QList<QList<QString>> sessions;
            auto progress = [dlg, base, span](const QString& s, int p) {
                if (dlg) dlg->setImportProgress(tr("Firefox: %1").arg(s), base + span * p / 100);
                qApp->processEvents();
            };
            const ImportReport rep = FirefoxImporter::run(det, o, spaceId, cookies, sessions, progress);
            bookmarks += rep.bookmarks + rep.pins;
            passwords += rep.logins;
            if (det.primaryPassword && c.passwords) notes << tr("Firefox passwords are locked by a Primary Password.");
            for (const auto& window : sessions)
                for (const QString& url : window) addTab(new BrowserTab(spaceId, profileId, QUrl(url), false, m_stack), false);
        } else {
            const auto b = c.browserId == "edge" ? BrowserImporter::Edge : BrowserImporter::Chrome;
            if (!BrowserImporter::available(b)) continue;
            if (dlg) dlg->setImportProgress(tr("%1: bookmarks and history…").arg(BrowserImporter::name(b)), base + span / 3);
            qApp->processEvents();
            const ImportReport rep = BrowserImporter::import(b, spaceId);   // bookmarks + history together
            bookmarks += rep.bookmarks + rep.pins;
        }
    }
    scheduleRebuild();
    if (dlg) dlg->importFinished(bookmarks, passwords, notes.join(' '));
    updateZoomBadge();
}

// The Downloads pill / popover, plus the animated 1.5px indigo progress ring around the header Downloads button.
void MainWindow::ensureDownloads() {
    if (m_downloads) return;
    m_downloads = new DownloadsPill(this);
    if (!m_dlRing && m_hDownloads) m_dlRing = new ProgressRing(m_hDownloads);
    connect(m_downloads, &DownloadsPill::activityChanged, this, [this](bool active, double fraction) {
        if (m_dlRing) m_dlRing->setProgress(active, fraction);
    });
}

void MainWindow::toggleDownloads() {
    ensureDownloads();
    if (m_downloads->isVisible()) { m_downloads->hide(); return; }
    if (m_downloads->justClosed()) return;
    m_downloads->openList(anchorFor(m_hDownloads)->mapToGlobal(QPoint(anchorFor(m_hDownloads)->width(), anchorFor(m_hDownloads)->height())));
}


// ---- frameless chrome: resize borders + draggable title strip + rounded corners
#ifdef _WIN32
// Fallback edge-resize for when WM_NCHITTEST isn't honoured: a press within 6px of the border starts a system resize.
void MainWindow::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    applySidebarWidth();
    syncOverlays();
}

bool MainWindow::eventFilter(QObject* o, QEvent* e) {
    if (o == m_topTabs && m_topTabs) {
        // Tabs on top: 350 ms hover -> preview card under the tab; middle-click closes the tab.
        if (e->type() == QEvent::MouseMove) {
            const int i = m_topTabs->tabAt(static_cast<QMouseEvent*>(e)->position().toPoint());
            if (i != m_topPreviewIndex) { TabPreview::hide(); m_topPreviewIndex = i; if (i >= 0) m_topPreviewTimer.start(); }
        } else if (e->type() == QEvent::Leave || e->type() == QEvent::Wheel || e->type() == QEvent::Hide) {
            m_topPreviewTimer.stop();
            m_topPreviewIndex = -1;
            TabPreview::hide();
        } else if (e->type() == QEvent::MouseButtonPress) {
            m_topPreviewTimer.stop();
            TabPreview::hide();
            auto* me = static_cast<QMouseEvent*>(e);
            if (me->button() == Qt::MiddleButton) {
                const int i = m_topTabs->tabAt(me->position().toPoint());
                if (i >= 0) { closeTab(tabById(m_topTabs->tabData(i).toString())); return true; }
            }
        }
    }
    if (e->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(e);
        if (ke->modifiers() & Qt::ControlModifier && ke->key() != Qt::Key_Control) m_ctrlUsed = true;
        // Ctrl+Z with Qt focus (not in a text field) undoes the last zap / unpin.
        if (ke->key() == Qt::Key_Z && ke->modifiers() == Qt::ControlModifier && !qobject_cast<QLineEdit*>(o)
            && !qobject_cast<QPlainTextEdit*>(o) && !QApplication::activeModalWidget()) {
            if (auto* w = qobject_cast<QWidget*>(o); w && w->window() == this && undoLast(true)) return true;
        }
    }
    // Esc with Qt focus (not inside a text field) leaves fullscreen when nothing else is open.
    if (e->type() == QEvent::KeyPress && (m_userFullscreen || m_pageFullscreen)
        && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Escape && !qobject_cast<QLineEdit*>(o)
        && !QApplication::activePopupWidget() && !QApplication::activeModalWidget()) {
        if (auto* w = qobject_cast<QWidget*>(o); w && w->window() == this) {
            if (closeTransient() || exitFullscreenIfAny()) return true;
        }
    }
    if (o == this) {
        switch (e->type()) {
        case QEvent::Move: break;
        case QEvent::Show: case QEvent::Hide: syncOverlays(); break;
        default: break;
        }
    }
    if (o == m_grip) {
        if (e->type() == QEvent::MouseButtonDblClick) { setRail(!m_rail); return true; }
        if (e->type() == QEvent::MouseMove && (static_cast<QMouseEvent*>(e)->buttons() & Qt::LeftButton)) {
            dragSidebarTo(m_central->mapFromGlobal(static_cast<QMouseEvent*>(e)->globalPosition().toPoint()).x());
            return true;
        }
        if (e->type() == QEvent::MouseButtonRelease) { endSidebarDrag(); return true; }
        if (e->type() == QEvent::MouseButtonPress) return true;
        return false;
    }
    if (e->type() == QEvent::MouseButtonPress && !isMaximized() && !isFullScreen()) {
        auto* w = qobject_cast<QWidget*>(o);
        auto* me = static_cast<QMouseEvent*>(e);
        if (w && w->window() == this && me->button() == Qt::LeftButton && windowHandle()) {
            const QPoint p = mapFromGlobal(me->globalPosition().toPoint());
            const int b = 8;          // resize band on all 4 edges + 4 corners
            Qt::Edges ed;
            if (p.x() < b) ed |= Qt::LeftEdge;
            if (p.x() >= width() - b) ed |= Qt::RightEdge;
            if (p.y() < b) ed |= Qt::TopEdge;
            if (p.y() >= height() - b) ed |= Qt::BottomEdge;
            if (ed) { windowHandle()->startSystemResize(ed); return true; }
        }
    }
    return QWidget::eventFilter(o, e);
}

bool MainWindow::nativeEvent(const QByteArray& type, void* message, qintptr* result) {
    if (type == "windows_generic_MSG") {
        const MSG* msg = static_cast<const MSG*>(message);
        if (msg->message == WM_NCCALCSIZE && msg->wParam) {
            // Client area = whole window (no native frame). When maximised Windows overhangs the monitor by the
            // sizing-frame width, so pull the rectangle back in.
            if (IsZoomed(msg->hwnd)) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam);
                const int fx = GetSystemMetrics(SM_CXSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                const int fy = GetSystemMetrics(SM_CYSIZEFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                params->rgrc[0].left += fx; params->rgrc[0].right -= fx;
                params->rgrc[0].top += fy; params->rgrc[0].bottom -= fy;
            }
            *result = 0;
            return true;
        }
        if (msg->message == WM_NCACTIVATE) {
            // Default handling repaints the (hidden) native frame in the Windows accent colour on activation, which
            // shows as a 1px cyan/blue line along y = 0. lParam = -1 tells Windows not to repaint the non-client area.
            *result = DefWindowProcW(msg->hwnd, WM_NCACTIVATE, msg->wParam, -1);
            return true;
        }
        if (msg->message == WM_NCHITTEST) {
            const qreal dpr = devicePixelRatioF();
            const QPoint p = mapFromGlobal(QPoint(int(GET_X_LPARAM(msg->lParam) / dpr), int(GET_Y_LPARAM(msg->lParam) / dpr)));
            if (!isMaximized() && !isFullScreen()) {
                const int b = 8;          // resize band on all 4 edges + 4 corners
                const bool overCaption = m_winControls && p.x() >= m_winControls->mapTo(this, QPoint(0, 0)).x();
                const bool l = p.x() < b, r = p.x() >= width() - b, bo = p.y() >= height() - b;
                const bool t = p.y() < (overCaption && !r ? 3 : b);    // keep the close/max buttons clickable to the top edge
                if (t && l) { *result = HTTOPLEFT; return true; }
                if (t && r) { *result = HTTOPRIGHT; return true; }
                if (bo && l) { *result = HTBOTTOMLEFT; return true; }
                if (bo && r) { *result = HTBOTTOMRIGHT; return true; }
                if (l) { *result = HTLEFT; return true; }
                if (r) { *result = HTRIGHT; return true; }
                if (t) { *result = HTTOP; return true; }
                if (bo) { *result = HTBOTTOM; return true; }
            }
            if (m_header && m_header->isVisible() && p.y() < m_header->height()) {   // blank header = caption
                QWidget* w = childAt(p);
                if (!w || w->property("dragRegion").toBool()) { *result = HTCAPTION; return true; }
            }
        }
    }
    return QWidget::nativeEvent(type, message, result);
}
void MainWindow::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    applyShellLayout();
    syncOverlays();
    // A frameless Qt window is a bare WS_POPUP; give it the sizing/min/max styles so edge-resize and Aero Snap work.
    static bool styled = false;
    if (!styled) {
        styled = true;
        HWND h = reinterpret_cast<HWND>(winId());
        SetWindowLongPtrW(h, GWL_STYLE, GetWindowLongPtrW(h, GWL_STYLE) | WS_THICKFRAME | WS_MAXIMIZEBOX | WS_MINIMIZEBOX);
        SetWindowPos(h, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        Theme::instance()->applyWindowEffects(this);   // border colour #E5E7EB must be set after the style change
    }
}
#else
bool MainWindow::nativeEvent(const QByteArray& t, void* m, qintptr* r) { return QWidget::nativeEvent(t, m, r); }
void MainWindow::showEvent(QShowEvent* e) { QWidget::showEvent(e); }
#endif

} // namespace sb
