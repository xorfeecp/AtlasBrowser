#include "model/Workspace.h"
#include "storage/Database.h"
#include <algorithm>
#include <QStringList>
#include <QHash>
#include <QDateTime>

namespace sb {

Workspace* Workspace::instance() {
    static Workspace* w = new Workspace;
    return w;
}

QList<QColor> Workspace::palette() {
    return { QColor("#E8A0AE"), QColor("#8CC7A1"), QColor("#8FB3E8"), QColor("#F2C46D"),
             QColor("#B9A3E3"), QColor("#7FC8C8"), QColor("#E89F7B"), QColor("#A3A8B3") };
}

template <class T>
static int nextPos(const QList<T>& list) {
    int p = 0;
    for (const auto& x : list) p = std::max(p, x.position + 1);
    return p;
}

void Workspace::load() {
    m_profiles.clear(); m_spaces.clear(); m_folders.clear(); m_pins.clear(); m_groups.clear();
    invalidateBookmarks();

    auto q = Database::exec("SELECT id,name,color FROM profiles ORDER BY position");
    while (q.next()) m_profiles.push_back({q.value(0).toString(), q.value(1).toString(), QColor(q.value(2).toString())});
    if (m_profiles.isEmpty()) addProfile("Personal", palette()[2]);

    q = Database::exec("SELECT id,name,color,profile_id,position,split_json FROM spaces ORDER BY position");
    while (q.next())
        m_spaces.push_back({q.value(0).toString(), q.value(1).toString(), QColor(q.value(2).toString()),
                            q.value(3).toString(), q.value(4).toInt(), q.value(5).toString()});
    if (m_spaces.isEmpty()) {
        Space s = addSpace("Home", palette()[0], m_profiles.first().id);
        addPin(s.id, "GitHub", "https://github.com", {}, true);
        addPin(s.id, "Are.na", "https://www.are.na", {}, true);
        addPin(s.id, "Wikipedia", "https://www.wikipedia.org", {}, true);
    }

    q = Database::exec("SELECT id,space_id,parent_id,name,collapsed,position,feed_url,last_fetch FROM pin_folders ORDER BY position");
    while (q.next()) {
        PinFolder f;
        f.id = q.value(0).toString(); f.spaceId = q.value(1).toString(); f.parentId = q.value(2).toString();
        f.name = q.value(3).toString(); f.collapsed = q.value(4).toBool(); f.position = q.value(5).toInt();
        f.feedUrl = q.value(6).toString(); f.lastFetch = q.value(7).toLongLong();
        m_folders.push_back(f);
    invalidateBookmarks();
    }
    m_pins.clear();  // first-run seeding above already pushed them; reload from DB to avoid duplicates
    q = Database::exec("SELECT id,space_id,folder_id,title,url,position,favorite FROM pins ORDER BY position");
    while (q.next()) {
        Pin p;
        p.id = q.value(0).toString(); p.spaceId = q.value(1).toString(); p.folderId = q.value(2).toString();
        p.title = q.value(3).toString(); p.url = q.value(4).toString(); p.position = q.value(5).toInt();
        p.favorite = q.value(6).toBool();
        m_pins.push_back(p);
    }
    q = Database::exec("SELECT id,space_id,name,color,collapsed,position FROM tab_groups ORDER BY position");
    while (q.next())
        m_groups.push_back({q.value(0).toString(), q.value(1).toString(), q.value(2).toString(),
                            QColor(q.value(3).toString()), q.value(4).toBool(), q.value(5).toInt()});

    const QString last = Database::setting("ui.currentSpace").toString();
    m_current = space(last).id.isEmpty() ? m_spaces.first().id : last;
}

void Workspace::ensureDefaultWorkspaces() {
    if (Database::setting("atlas.workspacesSeeded", false).toBool()) return;
    Database::setSetting("atlas.workspacesSeeded", true);
    auto findByName = [this](const QString& n) -> QString {
        for (const auto& s : m_spaces) if (s.name.compare(n, Qt::CaseInsensitive) == 0) return s.id;
        return {};
    };
    struct Def { QString name; QColor color; };
    const Def defs[] = {{"Personal", QColor("#6366F1")}, {"Work", QColor("#F59E0B")}, {"Study", QColor("#10B981")}};
    QStringList order;
    for (const auto& d : defs) {
        QString id = findByName(d.name);
        if (id.isEmpty() && d.name == "Personal") {
            id = findByName("Home");                 // the first-run Space becomes Personal (keeps its sign-ins)
            if (!id.isEmpty()) { Space s = space(id); s.name = d.name; s.color = d.color; updateSpace(s); }
        }
        if (id.isEmpty()) {
            // Personal shares the first (existing) profile; Work and Study get fresh, isolated ones.
            const QString profileId = d.name == "Personal" ? m_profiles.first().id : addProfile(d.name, d.color).id;
            id = addSpace(d.name, d.color, profileId).id;
        }
        order << id;
    }
    // Personal, Work, Study first; everything else keeps its order after them.
    int pos = 0;
    for (const auto& id : order) { Space s = space(id); s.position = pos++; updateSpace(s); }
    QList<Space> rest;
    for (const auto& s : m_spaces) if (!order.contains(s.id)) rest << s;
    std::sort(rest.begin(), rest.end(), [](const Space& a, const Space& b) { return a.position < b.position; });
    for (Space s : rest) { s.position = pos++; updateSpace(s); }
    std::sort(m_spaces.begin(), m_spaces.end(), [](const Space& a, const Space& b) { return a.position < b.position; });
    if (space(m_current).id.isEmpty()) m_current = order.first();
    emit spacesChanged();
}

// ---------------------------------------------------------------- profiles
Profile Workspace::profile(const QString& id) const {
    for (const auto& p : m_profiles) if (p.id == id) return p;
    return m_profiles.isEmpty() ? Profile{} : m_profiles.first();
}

Profile Workspace::addProfile(const QString& name, const QColor& color) {
    Profile p{Database::newId(), name, color.isValid() ? color : palette()[m_profiles.size() % 8]};
    Database::exec("INSERT INTO profiles(id,name,color,position) VALUES(?,?,?,?)",
                   {p.id, p.name, p.color.name(), int(m_profiles.size())});
    m_profiles.push_back(p);
    emit profilesChanged();
    return p;
}

void Workspace::renameProfile(const QString& id, const QString& name) {
    for (auto& p : m_profiles) if (p.id == id) p.name = name;
    Database::exec("UPDATE profiles SET name=? WHERE id=?", {name, id});
    emit profilesChanged();
}

void Workspace::removeProfile(const QString& id) {
    if (m_profiles.size() <= 1) return;
    m_profiles.erase(std::remove_if(m_profiles.begin(), m_profiles.end(), [&](auto& p) { return p.id == id; }),
                     m_profiles.end());
    Database::exec("DELETE FROM profiles WHERE id=?", {id});
    for (auto& s : m_spaces)
        if (s.profileId == id) { s.profileId = m_profiles.first().id; updateSpace(s); }
    emit profilesChanged();
}

// ------------------------------------------------------------------ spaces
Space Workspace::space(const QString& id) const {
    for (const auto& s : m_spaces) if (s.id == id) return s;
    return {};
}

void Workspace::setCurrentSpace(const QString& id) {
    if (id == m_current || space(id).id.isEmpty()) return;
    m_current = id;
    Database::setSetting("ui.currentSpace", id);
    Database::setSetting("profile.lastSpace." + space(id).profileId, id);   // so switching back to a profile restores its last Space
    emit currentSpaceChanged(id);
}

Space Workspace::addSpace(const QString& name, const QColor& color, const QString& profileId) {
    Space s{Database::newId(), name, color, profileId, nextPos(m_spaces), {}};
    Database::exec("INSERT INTO spaces(id,name,color,profile_id,position) VALUES(?,?,?,?,?)",
                   {s.id, s.name, s.color.name(), s.profileId, s.position});
    m_spaces.push_back(s);
    emit spacesChanged();
    return s;
}

void Workspace::updateSpace(const Space& s) {
    for (auto& x : m_spaces) if (x.id == s.id) x = s;
    Database::exec("UPDATE spaces SET name=?,color=?,profile_id=?,position=? WHERE id=?",
                   {s.name, s.color.name(), s.profileId, s.position, s.id});
    emit spacesChanged();
}

void Workspace::removeSpace(const QString& id) {
    if (m_spaces.size() <= 1) return;
    for (const auto& f : folders(id)) Database::exec("DELETE FROM feed_items WHERE folder_id=?", {f.id});
    Database::exec("DELETE FROM pins WHERE space_id=?", {id});
    Database::exec("DELETE FROM pin_folders WHERE space_id=?", {id});
    Database::exec("DELETE FROM tab_groups WHERE space_id=?", {id});
    Database::exec("DELETE FROM open_tabs WHERE space_id=?", {id});
    Database::exec("DELETE FROM spaces WHERE id=?", {id});
    auto gone = [&](const auto& x) { return x.spaceId == id; };
    m_pins.erase(std::remove_if(m_pins.begin(), m_pins.end(), gone), m_pins.end());
    m_folders.erase(std::remove_if(m_folders.begin(), m_folders.end(), gone), m_folders.end());
    invalidateBookmarks();
    m_groups.erase(std::remove_if(m_groups.begin(), m_groups.end(), gone), m_groups.end());
    m_spaces.erase(std::remove_if(m_spaces.begin(), m_spaces.end(), [&](auto& s) { return s.id == id; }),
                   m_spaces.end());
    if (m_current == id) { m_current.clear(); setCurrentSpace(m_spaces.first().id); }
    emit spacesChanged();
}

void Workspace::setSplitJson(const QString& spaceId, const QString& json) {
    for (auto& s : m_spaces) if (s.id == spaceId) s.splitJson = json;
    Database::exec("UPDATE spaces SET split_json=? WHERE id=?", {json, spaceId});
}

// -------------------------------------------------------------------- pins
QList<PinFolder> Workspace::folders(const QString& spaceId) const {
    QList<PinFolder> r;
    for (const auto& f : m_folders) if (f.spaceId == spaceId) r.push_back(f);
    return r;
}

void Workspace::markBookmarkRoot(const QString& folderId) {
    if (folderId.isEmpty()) return;
    QStringList roots = Database::setting("bookmarks.roots").toString().split(',', Qt::SkipEmptyParts);
    if (roots.contains(folderId)) return;
    roots << folderId;
    Database::setSetting("bookmarks.roots", roots.join(','));
    invalidateBookmarks();
    for (const auto& f : m_folders) if (f.id == folderId) { emit pinsChanged(f.spaceId); break; }
}

void Workspace::buildBookmarkCache() const {
    m_bmRoots = Database::setting("bookmarks.roots").toString().split(',', Qt::SkipEmptyParts);
    m_bmFolders.clear();
    m_bmValid = true;                                 // set first: isBookmarkRoot() below reads m_bmRoots
    QHash<QString, QStringList> kids;
    QStringList roots;
    for (const auto& f : m_folders) {
        if (!f.parentId.isEmpty()) kids[f.parentId] << f.id;
        if (isBookmarkRoot(f)) roots << f.id;
    }
    while (!roots.isEmpty()) {
        const QString id = roots.takeLast();
        if (m_bmFolders.contains(id)) continue;        // guards against a parent loop in old data
        m_bmFolders.insert(id);
        roots += kids.value(id);
    }
}

bool Workspace::isBookmarkRoot(const PinFolder& f) const {
    if (f.id.isEmpty() || !f.parentId.isEmpty() || f.isLive()) return false;
    if (!m_bmValid) buildBookmarkCache();
    if (m_bmRoots.contains(f.id)) return true;
    // Folders created by older importers, before roots were recorded.
    static const QStringList names = {"Firefox Bookmarks", "Bookmarks Menu", "Other Bookmarks", "Bookmarks Toolbar",
                                      "Chrome Bookmarks", "Edge Bookmarks", "Brave Bookmarks", "Arc Bookmarks"};
    return names.contains(f.name, Qt::CaseInsensitive);
}

bool Workspace::isInBookmarks(const QString& folderId) const {
    if (folderId.isEmpty()) return false;
    if (!m_bmValid) buildBookmarkCache();
    return m_bmFolders.contains(folderId);
}

QList<PinFolder> Workspace::bookmarkRoots(const QString& spaceId) const {
    QList<PinFolder> r;
    for (const auto& f : m_folders) if (f.spaceId == spaceId && isBookmarkRoot(f)) r.push_back(f);
    return r;
}

PinFolder Workspace::ensureBookmarksRoot(const QString& spaceId) {
    const QString key = "bookmarks.default." + spaceId;
    const QString id = Database::setting(key).toString();
    for (const auto& f : m_folders)
        if (f.id == id && f.spaceId == spaceId && f.parentId.isEmpty()) return f;
    for (const auto& f : m_folders)            // an earlier "Bookmarks" root (e.g. made in another mode)
        if (f.spaceId == spaceId && f.parentId.isEmpty() && f.name == QObject::tr("Bookmarks") && isBookmarkRoot(f)) {
            Database::setSetting(key, f.id);
            return f;
        }
    const PinFolder f = addFolder(spaceId, QObject::tr("Bookmarks"));
    markBookmarkRoot(f.id);
    Database::setSetting(key, f.id);
    return f;
}

Pin Workspace::addBookmark(const QString& spaceId, const QString& title, const QString& url, const QString& folderId) {
    const QString folder = folderId.isEmpty() ? ensureBookmarksRoot(spaceId).id : folderId;
    const Pin p = addPin(spaceId, title, url, folder, false);
    Database::exec("INSERT INTO pin_meta(pin_id,added) VALUES(?,?) ON CONFLICT(pin_id) DO UPDATE SET added=excluded.added",
                   {p.id, QDateTime::currentMSecsSinceEpoch()});
    return p;
}

QList<Pin> Workspace::bookmarks(const QString& spaceId) const {
    QList<Pin> r;
    for (const auto& p : m_pins) if (p.spaceId == spaceId && !p.folderId.isEmpty() && isInBookmarks(p.folderId)) r.push_back(p);
    return r;
}

QString Workspace::bookmarkKey(const QUrl& url) {
    QUrl u = url.adjusted(QUrl::RemoveFragment | QUrl::StripTrailingSlash | QUrl::NormalizePathSegments);
    QString k = u.toString(QUrl::FullyEncoded);
    if (k.startsWith("http://")) k = k.mid(7);
    else if (k.startsWith("https://")) k = k.mid(8);
    if (k.startsWith("www.")) k = k.mid(4);
    return k.toLower();
}

Pin Workspace::bookmarkForUrl(const QString& spaceId, const QUrl& url) const {
    if (url.isEmpty()) return {};
    const QString k = bookmarkKey(url);
    for (const auto& p : bookmarks(spaceId)) if (bookmarkKey(QUrl(p.url)) == k) return p;
    return {};
}

PinFolder Workspace::folder(const QString& id) const {
    for (const auto& f : m_folders) if (f.id == id) return f;
    return {};
}

QList<PinFolder> Workspace::liveFolders() const {
    QList<PinFolder> r;
    for (const auto& f : m_folders) if (f.isLive()) r.push_back(f);
    return r;
}

QList<Pin> Workspace::pins(const QString& spaceId) const {
    QList<Pin> r;
    for (const auto& p : m_pins) if (p.spaceId == spaceId && !p.favorite) r.push_back(p);
    return r;
}

QList<Pin> Workspace::favorites(const QString& spaceId) const {
    QList<Pin> r;
    for (const auto& p : m_pins) if (p.spaceId == spaceId && p.favorite) r.push_back(p);
    std::stable_sort(r.begin(), r.end(), [](const Pin& a, const Pin& b) { return a.position < b.position; });
    return r;
}

void Workspace::setFavoriteOrder(const QStringList& ids) {
    // Favourites are only ever compared with each other (pins() excludes them), so 0..n-1 is a safe, tie-free order.
    for (int i = 0; i < ids.size(); ++i) {
        Pin p = pin(ids[i]);
        if (p.id.isEmpty()) continue;
        p.position = i;
        updatePin(p);
    }
}

Pin Workspace::pin(const QString& id) const {
    for (const auto& p : m_pins) if (p.id == id) return p;
    return {};
}

Pin Workspace::addPin(const QString& spaceId, const QString& title, const QString& url,
                      const QString& folderId, bool favorite) {
    Pin p;
    p.id = Database::newId(); p.spaceId = spaceId; p.folderId = folderId; p.title = title; p.url = url;
    p.position = nextPos(m_pins); p.favorite = favorite;
    Database::exec("INSERT INTO pins(id,space_id,folder_id,title,url,position,favorite) VALUES(?,?,?,?,?,?,?)",
                   {p.id, p.spaceId, p.folderId, p.title, p.url, p.position, int(p.favorite)});
    m_pins.push_back(p);
    emit pinsChanged(spaceId);
    return p;
}

void Workspace::updatePin(const Pin& p) {
    for (auto& x : m_pins) if (x.id == p.id) x = p;
    Database::exec("UPDATE pins SET folder_id=?,title=?,url=?,position=?,favorite=?,space_id=? WHERE id=?",
                   {p.folderId, p.title, p.url, p.position, int(p.favorite), p.spaceId, p.id});
    emit pinsChanged(p.spaceId);
}

void Workspace::removePin(const QString& id) {
    const Pin p = pin(id);
    m_pins.erase(std::remove_if(m_pins.begin(), m_pins.end(), [&](auto& x) { return x.id == id; }), m_pins.end());
    Database::exec("DELETE FROM pins WHERE id=?", {id});
    Database::exec("DELETE FROM pin_meta WHERE pin_id=?", {id});
    emit pinsChanged(p.spaceId);
    if (!p.id.isEmpty()) emit pinRemoved(p);
}

PinFolder Workspace::addFolder(const QString& spaceId, const QString& name, const QString& parentId,
                               const QString& feedUrl) {
    PinFolder f;
    f.id = Database::newId(); f.spaceId = spaceId; f.parentId = parentId; f.name = name;
    f.position = nextPos(m_folders); f.feedUrl = feedUrl;
    Database::exec("INSERT INTO pin_folders(id,space_id,parent_id,name,position,feed_url) VALUES(?,?,?,?,?,?)",
                   {f.id, f.spaceId, f.parentId, f.name, f.position, f.feedUrl});
    m_folders.push_back(f);
    invalidateBookmarks();
    emit pinsChanged(spaceId);
    return f;
}

void Workspace::updateFolder(const PinFolder& f) {
    for (auto& x : m_folders) if (x.id == f.id) x = f;
    invalidateBookmarks();
    Database::exec("UPDATE pin_folders SET parent_id=?,name=?,collapsed=?,position=?,feed_url=?,last_fetch=? WHERE id=?",
                   {f.parentId, f.name, int(f.collapsed), f.position, f.feedUrl, f.lastFetch, f.id});
    emit pinsChanged(f.spaceId);
}

void Workspace::removeFolder(const QString& id) {
    const PinFolder f = folder(id);
    QStringList children;
    for (const auto& child : m_folders) if (child.parentId == id) children << child.id;
    for (const auto& c : children) removeFolder(c);
    Database::exec("DELETE FROM pins WHERE folder_id=?", {id});
    Database::exec("DELETE FROM feed_items WHERE folder_id=?", {id});
    Database::exec("DELETE FROM pin_folders WHERE id=?", {id});
    m_pins.erase(std::remove_if(m_pins.begin(), m_pins.end(), [&](auto& p) { return p.folderId == id; }), m_pins.end());
    m_folders.erase(std::remove_if(m_folders.begin(), m_folders.end(), [&](auto& x) { return x.id == id; }),
                    m_folders.end());
    invalidateBookmarks();
    emit pinsChanged(f.spaceId);
}

// -------------------------------------------------------------- feed items
QList<FeedItem> Workspace::feedItems(const QString& folderId, int limit) const {
    QList<FeedItem> r;
    auto q = Database::exec("SELECT id,title,url,published,is_read FROM feed_items WHERE folder_id=?"
                            " ORDER BY published DESC, id DESC LIMIT ?", {folderId, limit});
    while (q.next())
        r.push_back({q.value(0).toLongLong(), folderId, q.value(1).toString(), q.value(2).toString(),
                     q.value(3).toLongLong(), q.value(4).toBool()});
    return r;
}

int Workspace::unreadCount(const QString& folderId) const {
    return Database::scalar("SELECT COUNT(*) FROM (SELECT is_read FROM feed_items WHERE folder_id=?"
                            " ORDER BY published DESC, id DESC LIMIT 25) WHERE is_read=0", {folderId}, 0).toInt();
}

void Workspace::markFeedItemRead(qint64 id) {
    const QString folderId = Database::scalar("SELECT folder_id FROM feed_items WHERE id=?", {id}).toString();
    Database::exec("UPDATE feed_items SET is_read=1 WHERE id=?", {id});
    emit feedChanged(folderId);
}

void Workspace::markFolderRead(const QString& folderId) {
    Database::exec("UPDATE feed_items SET is_read=1 WHERE folder_id=?", {folderId});
    emit feedChanged(folderId);
}

// ------------------------------------------------------------------ groups
QList<TabGroup> Workspace::groups(const QString& spaceId) const {
    QList<TabGroup> r;
    for (const auto& g : m_groups) if (g.spaceId == spaceId) r.push_back(g);
    return r;
}

TabGroup Workspace::group(const QString& id) const {
    for (const auto& g : m_groups) if (g.id == id) return g;
    return {};
}

TabGroup Workspace::addGroup(const QString& spaceId, const QString& name, const QColor& color) {
    TabGroup g{Database::newId(), spaceId, name, color, false, nextPos(m_groups)};
    Database::exec("INSERT INTO tab_groups(id,space_id,name,color,position) VALUES(?,?,?,?,?)",
                   {g.id, g.spaceId, g.name, g.color.name(), g.position});
    m_groups.push_back(g);
    emit groupsChanged(spaceId);
    return g;
}

void Workspace::updateGroup(const TabGroup& g) {
    for (auto& x : m_groups) if (x.id == g.id) x = g;
    Database::exec("UPDATE tab_groups SET name=?,color=?,collapsed=?,position=? WHERE id=?",
                   {g.name, g.color.name(), int(g.collapsed), g.position, g.id});
    emit groupsChanged(g.spaceId);
}

void Workspace::removeGroup(const QString& id) {
    const TabGroup g = group(id);
    m_groups.erase(std::remove_if(m_groups.begin(), m_groups.end(), [&](auto& x) { return x.id == id; }),
                   m_groups.end());
    Database::exec("DELETE FROM tab_groups WHERE id=?", {id});
    emit groupsChanged(g.spaceId);
}

} // namespace sb
