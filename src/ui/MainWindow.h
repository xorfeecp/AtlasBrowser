#pragma once
#include "core/ComUtil.h"
#include "ui/Sidebar.h"
#include "features/FirefoxImporter.h"
#include "model/Workspace.h"
#include "ui/OnboardingDialog.h"
#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QWidget>
#include <QSet>

class QStackedWidget;
class QTabBar;
class QHBoxLayout;
class QLabel;
class QToolButton;
class QVariantAnimation;
class QPushButton;
class QAction;

namespace sb {

class BrowserTab;
class WebView;
class Omnibox;
class BookmarksPopover;
class CommandPalette;
class SplitView;
class PeekWindow;
class PipWindow;
class LiveFolderWorker;
class FindPill;
class FirefoxImportCard;
class BoostsPopover;
class DownloadsPill;
class WindowControls;
class CornerOverlay;
struct QuickEntry;
class AiPanel;
class HiddenElementsPopover;
class CtrlBadges;
class QrPopover;
class ZoomPopover;
class ActionPill;
class Updater;
class ProgressRing;

class MainWindow : public QWidget {
    Q_OBJECT
public:
    MainWindow();
    ~MainWindow() override;

    // Set by main() before the window is built: --private (Guest / InPrivate window, nothing saved) and
    // --window (an extra window, e.g. a torn-off tab: no session restore / save, no welcome).
    static inline bool s_privateWindow = false;
    static inline bool s_ephemeral = false;
    void setZenMode(bool on);
    bool zenMode() const { return m_zen; }

    BrowserTab* newTab(const QUrl& url = {}, bool activate = true, bool inPrivate = false);
    void openUrl(const QUrl& url, bool inNewTab);

    // ---- redesign (MainWindowRedesign.cpp)
    // CI / QA: start, load a local page, check the data folder, save screenshots, write a JSON report and quit.
    void runSmokeTest(const QString& reportPath);
    static inline QString s_smokeShotsDir;
    static inline QList<QPair<QString, qint64>> s_startupMarks;   // main(): startup phases (ms since epoch)
    static inline qint64 s_processStartMs = 0;
    static inline int s_smokeHoldSeconds = 0;
    static inline QString s_smokeLabel;       // overrides the edition in report/screenshot names (e.g. balanced-150)
    // Saves the session and starts a new process that waits for this one, then quits (mode switch, updates).
    void restartAtlas(const QStringList& extraArgs = {});
    void requestEditionSwitch(int edition = -1);      // -1: open Settings > Atlas Mode
    void importFromSetup(const QList<OnboardingDialog::ImportChoice>& list) { runTourImport(nullptr, list); }

protected:
    void closeEvent(QCloseEvent*) override;
    void changeEvent(QEvent*) override;
    bool eventFilter(QObject*, QEvent*) override;
    bool nativeEvent(const QByteArray& type, void* message, qintptr* result) override;
    void showEvent(QShowEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void fadeCanvas();
    QColor m_canvasShown, m_glowShown;
    class QVariantAnimation* m_canvasAnim = nullptr;

private:
    // ---- redesign layer
    void initRedesign();
    void applyEditionPresentation();
    void applyMinorPerf(const QList<int>& actions);
    void offerOptimisation(const QString& reason, const QList<int>& recommendations);
    void optimiseNow(const QList<int>& recommendations);
    void showUpdateNotice();
    void offerCrashReports();
    void openLibrary(const QString& page);
    void openDiagnostics();
    void intelligenceAction(const QString& action);
    void saveNamedSession(const QString& name);
    void registerRedesignCommands();
    void openSettingsPage(const QString& page);
    // ---- toolbar (ui/redesign/Toolbar.cpp): one priority system for every header item
    struct TbItem {
        QString id;                            // Settings > Toolbar key ("" = always on in its context)
        QPointer<QWidget> w;
        int priority = 0;                      // >= 100: essential, never moved to the overflow menu
        std::function<bool()> wanted;          // logical visibility (mode, Zen, layout, content)
        QString label;
        int glyph = 0;
        std::function<void(QWidget* anchor)> trigger;   // from the overflow menu
    };
    QList<TbItem> m_tb;
    QList<int> m_tbOverflow;
    QToolButton* m_moreBtn = nullptr;
    class ToolbarPill* m_zenBtn = nullptr;
    class ResourceIndicator* m_ramInd = nullptr;
    class MediaController* m_mediaCtl = nullptr;
    bool m_inRelayout = false;
    void initToolbar();
    void relayoutHeader();
    void openToolbarOverflow();
    bool ramIndicatorWanted() const;

    void updateResourceIndicator();
    QWidget* anchorFor(QWidget* b) const;
    // CI smoke test extras (ui/redesign/SmokeExtras.cpp)
    using SmokeCheck = std::function<void(const QString&, bool, const QString&)>;
    void smokeToolbar(const SmokeCheck& check, const QString& shots, const QString& tag);
    void smokeMedia(SmokeCheck check, QString shots, QString tag, std::function<void()> done);
    void smokeTabs(SmokeCheck check, std::function<void()> done);
    void smokePerf(SmokeCheck check, std::function<void()> done);
    void smokeFeel(SmokeCheck check, std::function<void()> done);
    void smokeLoad(SmokeCheck check, std::function<void()> done);   // New Tab, real sites (Atlas vs engine), scrolling, many tabs   // frame times of resize, drag, switching, typing
    void dragSidebarTo(int x);          // the grip: continuous width, down to the icon column
    void endSidebarDrag();
    static constexpr int kSidebarMin = 150, kSidebarMax = 420;   // startup, idle wake-ups, CPU, processes   // tab / split / session lifecycle, repeated
    QString m_settingsPage;
    class NotificationCenter* m_notices = nullptr;
    class UpdateManager* m_updates = nullptr;
    QPointer<QWidget> m_library;
    QPointer<QWidget> m_settingsWin;
    QPointer<QWidget> m_diag;
    bool m_perfDeferred = false;

    // setup
    void buildUi();
    void registerCommands();
    void addCommand(const QString& id, const QString& title, const QStringList& aliases,
                    const QKeySequence& key, std::function<void(const QString&)> fn,
                    const QList<QKeySequence>& extraKeys = {});
    bool routeShortcut(const QKeySequence& k);

    // tabs
    void addTab(BrowserTab* tab, bool activate);
    void wireTab(BrowserTab* tab);
    void wireView(BrowserTab* tab, WebView* view);
    void activateTab(BrowserTab* tab);
    void closeTab(BrowserTab* tab);
    BrowserTab* tabById(const QString& id) const;
    QList<BrowserTab*> spaceTabs(const QString& spaceId) const;
    QList<BrowserTab*> currentTabs() const;
    WebView* activeView() const;
    void cycleTab(int delta);
    void openPin(const QString& pinId, bool newTab);
    void showTabMenu(BrowserTab* tab, const QPoint& globalPos);
    void pinTab(BrowserTab* tab, const QString& folderId, bool favorite = false);
    void handleNewWindow(BrowserTab* source, const QUrl& url, com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args);
    void handleWebMessage(BrowserTab* tab, const QJsonObject& msg);

    // spaces & layout
    void switchSpace(const QString& spaceId);
    void showCurrent();
    void scheduleRebuild();
    void rebuildChrome();               // refreshSidebarTabs() + refreshTopTabBar()
    void refreshSidebarTabs();
    void refreshTopTabBar();
    void toggleSidebarFold();
    void setTopTabs(bool on);
    void setSidebarDrawer(bool hidden);
    void setRail(bool on);              // 54px icons-only sidebar
    void applyProfileTint();
    void placeMedia();                  // sidebar card vs 28px header pill
    void openPipFor(BrowserTab* t);
    bool m_rail = false;
    void applyShellLayout();
    void applySidebarWidth();
    void syncOverlays();
    bool closeTransient();
    void gotoSlot(int n);
    void runStartAction(const QString& id);
    QRect contentGlobalRect() const;
    void updateNavState();

    // split view
    SplitView* splitFor(const QString& spaceId) const { return m_splits.value(spaceId); }
    void splitAdd(BrowserTab* other = nullptr);
    void unsplit();
    // Leaves split view in `spaceId`; `keep` (when still open) becomes the visible tab, `closing` is never re-activated.
    void unsplitSpace(const QString& spaceId, BrowserTab* keep, BrowserTab* closing = nullptr);
    void closeSplitPane(const QString& spaceId, BrowserTab* t);
    void saveSplit(const QString& spaceId);
    void restoreSplit(const QString& spaceId);
    void showSplitDropZone(const QString& tabId);

    // page tools
    void toggleReader();
    void openFind();
    void openBoosts();
    void applyMargins();
    void startHidePicker();
    void restoreHidden();
    void editSiteCss();
    void capture(const QString& mode);            // "visible" | "region" | "full"
    void togglePip();
    void zoomStep(int dir, bool quiet = false);
    void translatePage(bool always);
    void maybeAutoTranslate(BrowserTab* tab, const QString& lang);
    void peek(BrowserTab* from, const QUrl& url);
    void runImport(const QString& what);
    void openFirefoxOnboarding();
    void runFirefoxImport(const FirefoxImporter::Detection& det, const FirefoxImporter::Options& opts, FirefoxImportCard* card);          // one-click "Import Everything from Firefox"
    void openSettings();
    void suspendTick();

    // session
    struct SessionRow { QString id, spaceId, groupId, url, title; bool keepAwake = false, active = false; QString pinId; };
    QList<SessionRow> sessionSnapshot() const;      // what saveSession() writes: one row per restorable tab
    static void writeSession(const QList<SessionRow>& rows);
    QByteArray m_lastSessionHash;                   // last rows written by saveSession()
    void saveSession();
    void restoreSession();

    void onQuickEntry(const QuickEntry& e, bool newTab);
    void toast(const QString& text);
    void recordPerformance();
    QPointer<class FrameProbe> m_perfProbe;
    int m_perfRecordMs = 30000;
    QHash<QString, double>* m_switchPhases = nullptr;   // smoke: where a tab switch spends its time
    QList<double> m_perfTabSwitchMs;                // while recording: each tab switch until Atlas was idle again
    QStringList m_perfLoads;                        // while recording: one line per page load (no addresses)

    Sidebar* m_sidebar = nullptr;
    QWidget* m_central = nullptr;
    QHBoxLayout* m_hbox = nullptr;
    QWidget* m_topBar = nullptr;
    QHBoxLayout* m_topOmniSlot = nullptr;
    QHBoxLayout* m_topPins = nullptr;
    QHBoxLayout* m_topMediaSlot = nullptr;
    QTabBar* m_topTabs = nullptr;
    QToolButton* m_topSpaceBtn = nullptr;
    QWidget* m_contentFrame = nullptr;
    QStackedWidget* m_stack = nullptr;
    QWidget* m_empty = nullptr;
    QLabel* m_toast = nullptr;
    Omnibox* m_omnibox = nullptr;
    CommandPalette* m_palette = nullptr;
    LiveFolderWorker* m_feeds = nullptr;

    QList<BrowserTab*> m_tabs;
    QPointer<BrowserTab> m_active;
    QHash<QString, QString> m_activeBySpace;       // space -> tab id
    QHash<QString, SplitView*> m_splits;           // space -> split
    QHash<BrowserTab*, QUrl> m_markdownHints;
    QHash<BrowserTab*, QString> m_pageLang;
    QList<QUrl> m_closedUrls;
    QHash<QString, QString> m_closedTitles;      // url -> title, for the palette's Recently Closed
    QPointer<PeekWindow> m_peek;
    QPointer<PipWindow> m_pip;
    QPointer<QWidget> m_dropZone;

    QWidget* m_grip = nullptr;
    static constexpr int kHeaderH = 36;
    QWidget* m_header = nullptr;
    QHBoxLayout* m_omniSlotHeader = nullptr;
    QHBoxLayout* m_headerMediaSlot = nullptr;
    QToolButton* m_hBack = nullptr;
    QToolButton* m_hForward = nullptr;
    QToolButton* m_hBoosts = nullptr;
    QToolButton* m_hExt = nullptr;
    class ExtensionToolbar* m_extBar = nullptr;
    QToolButton* m_hSplit = nullptr;
    QToolButton* m_hBookmarks = nullptr;
    QPointer<BookmarksPopover> m_bmPop;
    QToolButton* m_hDownloads = nullptr;
    QToolButton* m_hReload = nullptr;
    QToolButton* m_hNewTab = nullptr;   // "+" beside the Zen pill, tabs-on-top layout only

    // F11 / Esc fullscreen (window fullscreen chosen by the user, independent of HTML5 page fullscreen)
    bool m_userFullscreen = false;
    bool m_wasMaximized = false;
    QWidget* m_fsPill = nullptr;        // "Exit Fullscreen (Esc)" pill near the top edge
    QTimer m_fsTimer;
    void setWindowFullscreen(bool on);
    void pollFullscreenPill();
    bool exitFullscreenIfAny();

    // Bookmarks popover (Ctrl+Shift+B, toolbar button) and the address bar's star
    void toggleBookmarks();
    void bookmarkCurrentPage();          // the address bar's star
    void updateBookmarkStar();
    BookmarksPopover* bookmarksPopover();

    // Ctrl+Tab MRU switcher
    QList<QPointer<BrowserTab>> m_mru;
    class TabSwitcher* m_switcher = nullptr;
    void mruStep(int dir);
    void touchMru(BrowserTab* t);

    // press-and-hold / right-click history on Back / Forward
    void showHistoryMenu(QToolButton* anchor, bool back);
    void armHistoryHold(QToolButton* b, bool back);

    // link hover URL pill (bottom-left of the page)
    QLabel* m_linkPill = nullptr;
    void showLinkPill(const QString& text);

    // sidebar collapse animation (160ms OutCubic)
    QVariantAnimation* m_sidebarAnim = nullptr;
    void animateSidebar(bool show);

    // extensions from .crx files / the Chrome Web Store
    void installCrxFile(const QString& path);
    void installFromWebStore(const QString& idOrUrl, WebView* target = nullptr);
    void refreshExtensionsPopover();
    QSet<QString> m_crxBusy;
    void loadExtensionDir(const QString& dir, WebView* target = nullptr);

    void registerDefaultBrowser();
    void openWelcome();
    void applyAtlasMode(const QString& mode);
    void runTourImport(QPointer<OnboardingDialog> dlg, const QList<OnboardingDialog::ImportChoice>& list);
    void toggleDownloads();
    void ensureDownloads();
    ProgressRing* m_dlRing = nullptr;
    QTimer m_sessionTimer;              // periodic session snapshot for crash restore
    QTimer m_saveSoon;                  // debounced snapshot after every change (atomic session restore)
    QTimer m_thumbTimer;                // refreshes the active tab's hover-preview thumbnail
    QTimer m_topPreviewTimer;           // tabs on top: hover delay before the preview card
    int m_topPreviewIndex = -1;
    class ExtensionsPopover* m_extPop = nullptr;
    void toggleExtensions();
    int m_customSidebar = 0;
    bool m_pageFullscreen = false;
    WindowControls* m_winControls = nullptr;
    FindPill* m_find = nullptr;
    BoostsPopover* m_boosts = nullptr;
    DownloadsPill* m_downloads = nullptr;
    bool m_topTabsMode = false;
    bool m_drawer = false;
    bool m_restoring = false;
    QTimer m_rebuildTimer;
    QTimer m_suspendTimer;
    QTimer m_drawerTimer;               // polls the cursor while the sidebar is hidden (8px left-edge hover drawer)
    QWidget* m_drawerHost = nullptr;    // floating frosted card that temporarily carries the sidebar
    void pollDrawer();
    void showFloatDrawer();
    void hideFloatDrawer();
    QTimer m_toastTimer;

    // ---- Normal / Ultra-Low RAM Minimalistic (Zen) mode, Ctrl+Shift+M
    bool m_zen = false;
    bool m_preZenDrawer = false, m_preZenTopTabs = false;
    QPushButton* m_modePill = nullptr;       // header toggle pill
    QWidget* m_zenCenter = nullptr;          // Zen strip: centred domain pill + RAM badge
    QPushButton* m_zenDomain = nullptr;
    QPushButton* m_ramBadge = nullptr;
    QList<QWidget*> m_normalOnly;            // header widgets hidden in the Zen strip
    QTimer m_ramTimer;
    void updateRamBadge();
    void zenSqueeze();                       // suspend background tabs, LOW memory target, trim caches + working set
    void scheduleZenSuspend(BrowserTab* left);
    void showModeTip();

    // ---- AI side panel (Ctrl+E)
    AiPanel* m_ai = nullptr;
    void toggleAiPanel();

    // ---- Hidden Elements manager (Ctrl+Shift+U) + Ctrl+Z undo of zaps / unpins
    HiddenElementsPopover* m_hiddenPop = nullptr;
    struct UndoItem { int kind = 0; QString host, selector; Pin pin; qint64 at = 0; };   // kind 0 = zap, 1 = unpin
    QList<UndoItem> m_undo;
    bool m_undoing = false;
    bool undoLast(bool onlyRecent);

    // ---- Ctrl held 300 ms: number badges on favourites / tabs
    QTimer m_ctrlTimer;
    qint64 m_ctrlSince = 0;
    bool m_ctrlUsed = false;
    CtrlBadges* m_badges = nullptr;
    void pollCtrl();

    // ---- Space routing rules ("github.com -> Work")
    QString routedSpace(const QUrl& url) const;

    // ---- Copy Clean Link, QR, zoom badge
    QrPopover* m_qr = nullptr;
    ZoomPopover* m_zoomPop = nullptr;
    void copyCleanLink();
    void showQr();
    void updateZoomBadge();

    // ---- password vault pills
    ActionPill* m_pwPill = nullptr;
    QString m_lastPwOffer;
    void offerFill(BrowserTab* tab);
    void offerSave(BrowserTab* tab, const QString& user, const QString& pass);

    // ---- windows, updates, shortcuts
    void openNewWindow(const QStringList& args);
    Updater* m_updater = nullptr;
    QUrl m_updateUrl;
    QHash<QString, QAction*> m_actionsById;
    QHash<QString, QList<QKeySequence>> m_defaultKeys;
    QList<QKeySequence> effectiveKeys(const QString& id) const;
    void applyShortcutOverrides();
};

} // namespace sb
