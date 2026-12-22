#pragma once
#include "model/Types.h"
#include <QObject>
#include <QUrl>
#include <QList>
#include <QSet>
#include <QStringList>

namespace sb {

// In-memory model of Profiles, Spaces, Pins, Pin Folders, Live Folders and
// Tab Groups, written through to SQLite on every change.
class Workspace : public QObject {
    Q_OBJECT
public:
    static Workspace* instance();
    void load();
    // Atlas workspaces: makes sure Personal, Work and Study exist as the first three Spaces (Ctrl+1..3). Work and Study
    // each get their own profile, i.e. an isolated WebView2 cookie / storage folder (%LOCALAPPDATA%/Atlas/Workspaces/<id>).
    // Runs once; renamed or deleted workspaces are left alone afterwards.
    void ensureDefaultWorkspaces();

    // Profiles
    const QList<Profile>& profiles() const { return m_profiles; }
    Profile profile(const QString& id) const;
    Profile addProfile(const QString& name, const QColor& color = {});
    void renameProfile(const QString& id, const QString& name);
    void removeProfile(const QString& id); // spaces fall back to the first profile

    // Spaces
    const QList<Space>& spaces() const { return m_spaces; }
    Space space(const QString& id) const;
    QString currentSpaceId() const { return m_current; }
    Space currentSpace() const { return space(m_current); }
    void setCurrentSpace(const QString& id);
    Space addSpace(const QString& name, const QColor& color, const QString& profileId);
    void updateSpace(const Space& s);
    void removeSpace(const QString& id);
    void setSplitJson(const QString& spaceId, const QString& json);

    // Pins & folders
    QList<PinFolder> folders(const QString& spaceId) const;
    PinFolder folder(const QString& id) const;
    QList<Pin> pins(const QString& spaceId) const;
    QList<Pin> favorites(const QString& spaceId) const;
    Pin pin(const QString& id) const;
    Pin addPin(const QString& spaceId, const QString& title, const QString& url,
               const QString& folderId = {}, bool favorite = false);
    void updatePin(const Pin& p);
    void setFavoriteOrder(const QStringList& idsInOrder);   // re-uses the favourites' own position slots
    void removePin(const QString& id);
    PinFolder addFolder(const QString& spaceId, const QString& name,
                        const QString& parentId = {}, const QString& feedUrl = {});
    void updateFolder(const PinFolder& f);
    void removeFolder(const QString& id);       // also removes its pins + subfolders
    QList<PinFolder> liveFolders() const;

    // Imported browser bookmarks live in ordinary pin folders, but their top-level roots ("Firefox Bookmarks",
    // "Bookmarks Menu", "Other Bookmarks", "Chrome Bookmarks", ...) are shown in the collapsible Bookmarks drawer
    // instead of the Pinned section.
    void markBookmarkRoot(const QString& folderId);
    bool isBookmarkRoot(const PinFolder& f) const;
    bool isInBookmarks(const QString& folderId) const;   // the folder is a bookmark root or inside one
    QList<PinFolder> bookmarkRoots(const QString& spaceId) const;
    // One bookmark store: pins inside a bookmark root. The "Bookmarks" root is where new bookmarks go; it is made on
    // first use, so the star and the bookmarks popover work before anything was imported.
    PinFolder ensureBookmarksRoot(const QString& spaceId);
    QList<Pin> bookmarks(const QString& spaceId) const;              // every pin inside a bookmark root
    Pin bookmarkForUrl(const QString& spaceId, const QUrl& url) const;   // empty id when the page isn't bookmarked
    static QString bookmarkKey(const QUrl& url);
    Pin addBookmark(const QString& spaceId, const QString& title, const QString& url, const QString& folderId = {});   // dated, for Library                     // url compared without fragment / trailing slash

    // Feed items (Live Folders)
    QList<FeedItem> feedItems(const QString& folderId, int limit = 25) const;
    int unreadCount(const QString& folderId) const;
    void markFeedItemRead(qint64 id);
    void markFolderRead(const QString& folderId);

    // Tab groups
    QList<TabGroup> groups(const QString& spaceId) const;
    TabGroup group(const QString& id) const;
    TabGroup addGroup(const QString& spaceId, const QString& name, const QColor& color);
    void updateGroup(const TabGroup& g);
    void removeGroup(const QString& id);

    static QList<QColor> palette(); // soft accent colours for Spaces / groups

signals:
    void profilesChanged();
    void spacesChanged();
    void currentSpaceChanged(const QString& id);
    void pinsChanged(const QString& spaceId);
    void pinRemoved(const sb::Pin& pin);        // for Ctrl+Z (undo an accidental unpin)
    void groupsChanged(const QString& spaceId);
    void feedChanged(const QString& folderId);

private:
    Workspace() = default;
    QList<Profile> m_profiles;
    QList<Space> m_spaces;
    QList<PinFolder> m_folders;
    // Which folders sit inside a bookmark root. The sidebar asks for every pin on every rebuild, so this is cached
    // (rebuilt after any folder change) instead of walking parents and reading settings each time.
    mutable QSet<QString> m_bmFolders;
    mutable QStringList m_bmRoots;
    mutable bool m_bmValid = false;
    void invalidateBookmarks() { m_bmValid = false; }
    void buildBookmarkCache() const;
    QList<Pin> m_pins;
    QList<TabGroup> m_groups;
    QString m_current;
};

} // namespace sb
