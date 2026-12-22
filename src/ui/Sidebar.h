#pragma once
#include <QWidget>
#include <QTreeWidget>
#include <QPointer>
#include <QTimer>

class QGridLayout;
class QPoint;
class QLabel;
class QHBoxLayout;
class QVBoxLayout;
class QPushButton;
class QToolButton;

namespace sb {

class BrowserTab;
class FavoritesGrid;
class AccountBar;
class SpaceSwitcher;

enum ItemKind { KindSection = 1, KindFolder, KindPin, KindFeedItem, KindGroup, KindTab, KindNewTab };
enum ItemRole {
    RoleKind = Qt::UserRole + 1, RoleId, RoleBadge, RolePlaying, RoleColor, RoleSuspended,
    RoleUnread, RoleActive, RoleMuted, RoleProgress = Qt::UserRole + 52
};

// One Ctrl-hold badge target: favourite tile, tab row or the "+ New Tab" row, in visual order.
struct SlotTarget {
    enum Kind { Favorite, Tab, NewTab } kind;
    QString id;
    QRect global;
};

// Tree with drag support: tabs can be dragged onto Pins/folders (to pin),
// onto groups (to group), or onto the page (to split).
class SidebarTree : public QTreeWidget {
    Q_OBJECT
public:
    explicit SidebarTree(QWidget* parent = nullptr);
    void setCompact(bool c);
    bool compact() const { return m_compact; }

signals:
    void tabDragStarted(const QString& tabId);
    void tabDragFinished();
    void tabDroppedOnFolder(const QString& tabId, const QString& folderId); // folderId empty = Pins root
    void tabDroppedOnGroup(const QString& tabId, const QString& groupId);  // empty = ungroup
    void pinDroppedOnFolder(const QString& pinId, const QString& folderId);
    void closeClicked(QTreeWidgetItem* item);
    void muteClicked(QTreeWidgetItem* item);        // speaker icon on a tab that plays audio
    void tabDraggedOut(const QString& tabId);       // dropped outside the window: open it in a new window

protected:
    void startDrag(Qt::DropActions) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dropEvent(QDropEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void wheelEvent(QWheelEvent*) override;

private:
    void showPreview();
    void hidePreview();
protected:
    bool viewportEvent(QEvent* e) override;   // compact rail: plain tooltips for pins / folders / groups
public:
    static inline bool s_previewsEnabled = true;  // off in Zen mode
private:
    bool m_compact = false;
    QTimer* m_previewTimer = nullptr;      // 350ms hover -> tab preview card
    QPersistentModelIndex m_previewIdx;
};

class Sidebar : public QWidget {
    Q_OBJECT
public:
    enum class Mode { Expanded, Compact, Hidden };
    static constexpr int kCompactWidth = 52;       // icons-only rail ("Optimized" / Compact sidebar style)
    static constexpr int kExpandedDefault = 248;   // "Normal" / Expanded sidebar style
    explicit Sidebar(QWidget* parent = nullptr);

    void setMode(Mode m);
    Mode mode() const { return m_mode; }
    int expandedWidth() const { return m_expandedWidth; }
    void setExpandedWidth(int w);

    QVBoxLayout* omniboxSlot() const { return m_omniSlot; }
    QVBoxLayout* mediaSlot() const { return m_mediaSlot; }
    void setNavState(bool canBack, bool canForward);
    void openAccountSwitcher();
    QPoint boostsAnchorGlobal() const;
    void setHeaderMode(bool on);
    void setTopTabsMode(bool on);  // hides the tab list, keeps pins + spaces
    // Collapsible Bookmarks drawer under the favourites (Ctrl+Shift+B / header bookmark button).
    void setBookmarksOpen(bool open);
    bool bookmarksOpen() const { return m_bookmarksOpen; }

    // Scroll progress of a tab (0..1): repaints just that row's fill.
    void setTabProgress(const QString& tabId, double p);
    // Visual order of favourites, tab rows and "+ New Tab" (global rects), for Ctrl-hold badges and Ctrl+1..9.
    QList<SlotTarget> slotTargets() const;
    void setUpdateAvailable(const QString& version);
    // Global rects of the first workspace pills (Personal / Work / Study), for the Ctrl+1..3 badges.
    QList<QRect> workspacePillRects() const;  // shows the "Update Ready" pill in the footer (empty = hide)
    void startRename(const QString& tabId);

    // Rebuild from Workspace + the current Space's open tabs.
    void rebuild(const QList<BrowserTab*>& tabs, BrowserTab* active);

signals:
    void back();
    void forward();
    void reload();
    void newTab();
    void commandBar();
    void openPin(const QString& pinId, bool newTab);
    void openFeedItem(qint64 itemId, const QString& url);
    void activateTab(const QString& tabId);
    void closeTab(const QString& tabId);
    void muteTab(const QString& tabId);
    void tabContextMenu(const QString& tabId, const QPoint& globalPos);
    void pinTab(const QString& tabId, const QString& folderId);
    void moveTabToGroup(const QString& tabId, const QString& groupId);
    void switchSpace(const QString& spaceId);
    void newSpace();
    void editSpace(const QString& spaceId);
    void refreshFeed(const QString& folderId);
    void tabDragStarted(const QString& tabId);
    void tabDragFinished();
    void settings();
    void boosts();
    void foldToggled();
    void openPinInSplit(const QString& pinId);
    void favoriteToTab(const QString& pinId);
    void tabToFavorite(const QString& tabId);
    void bookmarksToggled(bool open);
    void renameTab(const QString& tabId, const QString& title);
    void scrollTopRequested(const QString& tabId);     // click on the tab that is already active
    void tabDraggedOut(const QString& tabId);
    void updateClicked();
    void openBookmarks();
    void openLibraryPage(const QString& page);         // "history" / "downloads"

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    void buildFavorites(const QString& spaceId, const QList<BrowserTab*>& tabs);
    void buildSpaces();
    void favoriteMenu(const QString& id, const QPoint& global);
    // topFilter (top level only): 0 = everything, 1 = Pinned (no bookmark roots), 2 = bookmark roots only
    void addFolderChildren(QTreeWidgetItem* parent, const QString& spaceId, const QString& folderId,
                           const QList<BrowserTab*>& tabs, int topFilter = 0);
    void onItemClicked(QTreeWidgetItem* item, int column);
    void onContextMenu(const QPoint& pos);
    BrowserTab* tabForPin(const QString& pinId, const QList<BrowserTab*>& tabs) const;

    Mode m_mode = Mode::Expanded;
    int m_expandedWidth = 240;
    bool m_topTabs = false;
    QVBoxLayout* m_root = nullptr;
    QWidget* m_dock = nullptr;
    QWidget* m_brand = nullptr;                  // "Atlas" with the compass, top of the expanded sidebar                   // bottom row: Bookmarks, History, Downloads, Settings, profile
    QList<QToolButton*> m_dockButtons;
    QWidget* m_navRow = nullptr;
    QToolButton* m_back = nullptr;
    QToolButton* m_forward = nullptr;
    QToolButton* m_boostBtn = nullptr;
    QWidget* m_railNav = nullptr;
    bool m_headerMode = false;
    QToolButton* m_foldBtn = nullptr;
    QLabel* m_spaceDot = nullptr;
    QHBoxLayout* m_spaceLay = nullptr;
    QVBoxLayout* m_omniSlot = nullptr;
    QPushButton* m_commandBtn = nullptr;
    FavoritesGrid* m_favs = nullptr;
    AccountBar* m_account = nullptr;
    QPointer<BrowserTab> m_activeTab;
    SidebarTree* m_tree = nullptr;
    QVBoxLayout* m_mediaSlot = nullptr;
    QWidget* m_spaceBar = nullptr;
    QLabel* m_spaceLabel = nullptr;
    QHBoxLayout* m_dots = nullptr;
    QWidget* m_wsRow = nullptr;          // workspace pills at the top of the sidebar
    QHBoxLayout* m_wsLay = nullptr;
    QList<QWidget*> m_wsPills;
    SpaceSwitcher* m_switcher = nullptr;
    QStringList m_expandedState;
    bool m_bookmarksOpen = true;
    QPushButton* m_updatePill = nullptr;
    QPointer<QWidget> m_renameEdit;

};

} // namespace sb
