#include "features/Importers.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QUrl>
#include <QColor>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QHash>
#include <functional>

namespace sb {

QString ImportReport::summary() const {
    if (!error.isEmpty()) return error;
    QStringList parts;
    if (spaces) parts << QObject::tr("%n space(s)", nullptr, spaces);
    if (profiles) parts << QObject::tr("%n profile(s)", nullptr, profiles);
    if (folders) parts << QObject::tr("%n folder(s)", nullptr, folders);
    if (pins) parts << QObject::tr("%n pin(s)", nullptr, pins);
    if (bookmarks) parts << QObject::tr("%n bookmark(s)", nullptr, bookmarks);
    if (history) parts << QObject::tr("%n history entries", nullptr, history);
    return parts.isEmpty() ? QObject::tr("Nothing to import.") : QObject::tr("Imported ") + parts.join(", ") + ".";
}

static QString localAppData() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation); }
static QString roamingAppData() {
    // AppDataLocation = %APPDATA%/<org>/<app>; go up to %APPDATA%
    QDir d(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
    d.cdUp(); d.cdUp();
    return d.absolutePath();
}

// ======================================================================= Arc
QString ArcImporter::findSidebarFile() {
    // Arc for Windows (MSIX): %LOCALAPPDATA%\Packages\TheBrowserCompany.Arc_*\LocalCache\Local\Arc\StorableSidebar.json
    QDir pk(localAppData() + "/Packages");
    for (const auto& d : pk.entryList({"TheBrowserCompany.Arc*"}, QDir::Dirs)) {
        const QString p = pk.filePath(d + "/LocalCache/Local/Arc/StorableSidebar.json");
        if (QFile::exists(p)) return p;
    }
    const QString direct = localAppData() + "/Arc/StorableSidebar.json";
    return QFile::exists(direct) ? direct : QString();
}

// Arc stores collections as flat arrays: [id, {obj}, id, {obj}, ...]
static QHash<QString, QJsonObject> flatMap(const QJsonArray& arr) {
    QHash<QString, QJsonObject> m;
    for (int i = 0; i + 1 < arr.size(); i += 2)
        if (arr[i].isString() && arr[i + 1].isObject()) m.insert(arr[i].toString(), arr[i + 1].toObject());
    // Some versions store plain objects with an "id" field instead.
    for (const auto& v : arr)
        if (v.isObject() && v.toObject().contains("id")) m.insert(v.toObject().value("id").toString(), v.toObject());
    return m;
}

// Find the first {red, green, blue} object (0..1 floats) under a theme blob.
static QColor findColor(const QJsonValue& v, int depth = 0) {
    if (depth > 12) return {};
    if (v.isObject()) {
        const auto o = v.toObject();
        if (o.contains("red") && o.contains("green") && o.contains("blue"))
            return QColor::fromRgbF(float(o.value("red").toDouble()), float(o.value("green").toDouble()),
                                    float(o.value("blue").toDouble()));
        for (auto it = o.begin(); it != o.end(); ++it)
            if (auto c = findColor(it.value(), depth + 1); c.isValid()) return c;
    } else if (v.isArray()) {
        for (const auto& x : v.toArray()) if (auto c = findColor(x, depth + 1); c.isValid()) return c;
    }
    return {};
}

static QString itemUrl(const QJsonObject& item) {
    const auto data = item.value("data").toObject();
    return data.value("tab").toObject().value("savedURL").toString();
}

static QString itemTitle(const QJsonObject& item) {
    const auto tab = item.value("data").toObject().value("tab").toObject();
    QString t = item.value("title").toString();
    if (t.isEmpty()) t = tab.value("savedTitle").toString();
    return t;
}

ImportReport ArcImporter::importSidebar(const QString& path) {
    ImportReport rep;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { rep.error = QObject::tr("Can't open %1").arg(path); return rep; }
    const auto root = QJsonDocument::fromJson(f.readAll()).object();
    const auto containers = root.value("sidebar").toObject().value("containers").toArray();
    QJsonObject main;
    for (const auto& c : containers)
        if (c.toObject().contains("spaces") && c.toObject().contains("items")) { main = c.toObject(); break; }
    if (main.isEmpty()) { rep.error = QObject::tr("This doesn't look like Arc's StorableSidebar.json."); return rep; }

    const auto spaces = flatMap(main.value("spaces").toArray());
    const auto items = flatMap(main.value("items").toArray());
    auto* ws = Workspace::instance();
    QHash<QString, QString> profileMap; // Arc profile dir -> our profile id

    // Keep Arc's space order (spaces array order)
    QStringList order;
    const auto arr = main.value("spaces").toArray();
    for (int i = 0; i < arr.size(); ++i) {
        if (arr[i].isString() && spaces.contains(arr[i].toString())) order << arr[i].toString();
        else if (arr[i].isObject()) order << arr[i].toObject().value("id").toString();
    }
    order.removeDuplicates();

    std::function<void(const QString&, const QString&, const QString&)> walk;
    walk = [&](const QString& itemId, const QString& spaceId, const QString& folderId) {
        const auto item = items.value(itemId);
        if (item.isEmpty()) return;
        const auto data = item.value("data").toObject();
        if (data.contains("tab")) {
            const QString url = itemUrl(item);
            if (url.isEmpty()) return;
            ws->addPin(spaceId, itemTitle(item).isEmpty() ? QUrl(url).host() : itemTitle(item), url, folderId);
            ++rep.pins;
        } else {
            // list (folder), splitView, easel...: treat as a folder if it has a title, else flatten
            QString sub = folderId;
            const QString title = item.value("title").toString();
            if (data.contains("list") || !title.isEmpty()) {
                sub = ws->addFolder(spaceId, title.isEmpty() ? QObject::tr("Folder") : title, folderId).id;
                ++rep.folders;
            }
            for (const auto& child : item.value("childrenIds").toArray()) walk(child.toString(), spaceId, sub);
        }
    };

    QString firstSpace;
    for (const auto& sid : order) {
        const auto sp = spaces.value(sid);
        if (sp.isEmpty()) continue;
        // Profile: {"default": true} or {"custom": {"_0": {"directoryBasename": "Profile 1"}}}
        QString profileId = ws->profiles().first().id;
        const auto prof = sp.value("profile").toObject();
        const QString dir = prof.value("custom").toObject().value("_0").toObject().value("directoryBasename").toString();
        if (!dir.isEmpty()) {
            if (!profileMap.contains(dir)) { profileMap.insert(dir, ws->addProfile("Arc · " + dir).id); ++rep.profiles; }
            profileId = profileMap.value(dir);
        }
        QColor color = findColor(sp.value("customInfo").toObject().value("windowTheme"));
        if (!color.isValid()) color = Workspace::palette()[rep.spaces % 8];
        const QString name = sp.value("title").toString().isEmpty() ? QObject::tr("Arc Space") : sp.value("title").toString();
        const Space s = ws->addSpace(name, color.lighter(115), profileId);
        if (firstSpace.isEmpty()) firstSpace = s.id;
        ++rep.spaces;

        // containerIDs: ["pinned", "<id>", "unpinned", "<id>"]
        const auto cids = sp.value("containerIDs").toArray();
        for (int i = 0; i + 1 < cids.size(); ++i) {
            if (cids[i].toString() != "pinned") continue;
            const auto container = items.value(cids[i + 1].toString());
            for (const auto& child : container.value("childrenIds").toArray()) walk(child.toString(), s.id, {});
        }
    }

    // Favorites ("top apps") -> favorite grid of the first imported space
    if (!firstSpace.isEmpty()) {
        for (auto it = items.begin(); it != items.end(); ++it) {
            const auto ic = it.value().value("data").toObject().value("itemContainer").toObject();
            if (!ic.value("containerType").toObject().contains("topApps")) continue;
            for (const auto& child : it.value().value("childrenIds").toArray()) {
                const auto fav = items.value(child.toString());
                const QString url = itemUrl(fav);
                if (url.isEmpty()) continue;
                ws->addPin(firstSpace, itemTitle(fav).isEmpty() ? QUrl(url).host() : itemTitle(fav), url, {}, true);
                ++rep.pins;
            }
        }
    }
    return rep;
}

ImportReport ArcImporter::importArchive(const QString& path) {
    ImportReport rep;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { rep.error = QObject::tr("Can't open %1").arg(path); return rep; }
    const auto doc = QJsonDocument::fromJson(f.readAll());
    // Collect every {savedURL, savedTitle} anywhere in the document.
    std::function<void(const QJsonValue&)> collect = [&](const QJsonValue& v) {
        if (v.isObject()) {
            const auto o = v.toObject();
            if (o.contains("savedURL")) {
                Database::exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES(?,?,?,?,?)",
                               {o.value("savedTitle").toString(), o.value("savedURL").toString(), "Arc Archive", "arc",
                                QDateTime::currentSecsSinceEpoch()});
                ++rep.bookmarks;
                return;
            }
            for (auto it = o.begin(); it != o.end(); ++it) collect(it.value());
        } else if (v.isArray()) {
            for (const auto& x : v.toArray()) collect(x);
        }
    };
    Database::transaction();
    collect(doc.isObject() ? QJsonValue(doc.object()) : QJsonValue(doc.array()));
    Database::commit();
    return rep;
}

// ================================================================= Browsers
QString BrowserImporter::name(Browser b) {
    switch (b) {
    case Chrome: return "Google Chrome";
    case Edge: return "Microsoft Edge";
    case Brave: return "Brave";
    case Firefox: return "Firefox";
    }
    return {};
}

static QString chromiumDir(BrowserImporter::Browser b) {
    switch (b) {
    case BrowserImporter::Chrome: return localAppData() + "/Google/Chrome/User Data";
    case BrowserImporter::Edge: return localAppData() + "/Microsoft/Edge/User Data";
    case BrowserImporter::Brave: return localAppData() + "/BraveSoftware/Brave-Browser/User Data";
    default: return {};
    }
}

bool BrowserImporter::available(Browser b) {
    if (b == Firefox) return QDir(roamingAppData() + "/Mozilla/Firefox/Profiles").exists();
    return QFile::exists(chromiumDir(b) + "/Default/Bookmarks") || QFile::exists(chromiumDir(b) + "/Default/History");
}

ImportReport BrowserImporter::import(Browser b, const QString& spaceId) {
    if (b == Firefox) return importFirefox(spaceId);
    return importChromium(chromiumDir(b), name(b), spaceId);
}

// Browsers keep their SQLite files locked while running: work on a copy.
static QString copyToTemp(const QString& src, QTemporaryDir& tmp) {
    const QString dst = tmp.filePath(QFileInfo(src).fileName());
    QFile::remove(dst);
    return QFile::copy(src, dst) ? dst : QString();
}

ImportReport BrowserImporter::importChromium(const QString& dir, const QString& label, const QString& spaceId) {
    ImportReport rep;
    auto* ws = Workspace::instance();

    // Bookmarks: JSON. Bookmark bar -> a pin folder; everything -> bookmarks table.
    QFile f(dir + "/Default/Bookmarks");
    if (f.open(QIODevice::ReadOnly)) {
        const auto roots = QJsonDocument::fromJson(f.readAll()).object().value("roots").toObject();
        Database::transaction();
        std::function<void(const QJsonObject&, const QString&, const QString&)> walk;
        walk = [&](const QJsonObject& node, const QString& path, const QString& pinFolder) {
            for (const auto& c : node.value("children").toArray()) {
                const auto o = c.toObject();
                if (o.value("type").toString() == "url") {
                    Database::exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES(?,?,?,?,?)",
                                   {o.value("name").toString(), o.value("url").toString(), path, label,
                                    QDateTime::currentSecsSinceEpoch()});
                    ++rep.bookmarks;
                    if (!pinFolder.isEmpty()) { ws->addPin(spaceId, o.value("name").toString(), o.value("url").toString(), pinFolder); ++rep.pins; }
                } else if (o.value("type").toString() == "folder") {
                    QString sub;
                    if (!pinFolder.isEmpty()) { sub = ws->addFolder(spaceId, o.value("name").toString(), pinFolder).id; ++rep.folders; }
                    walk(o, path + "/" + o.value("name").toString(), sub);
                }
            }
        };
        const auto bar = roots.value("bookmark_bar").toObject();
        if (!bar.value("children").toArray().isEmpty()) {
            const QString folder = ws->addFolder(spaceId, label + " " + QObject::tr("Bookmarks")).id;
            ws->markBookmarkRoot(folder);
            ++rep.folders;
            walk(bar, "Bookmarks bar", folder);
        }
        const auto other = roots.value("other").toObject();
        if (!other.value("children").toArray().isEmpty()) {
            const QString folder = ws->addFolder(spaceId, QObject::tr("Other Bookmarks")).id;
            ws->markBookmarkRoot(folder);
            ++rep.folders;
            walk(other, "Other", folder);
        }
        walk(roots.value("synced").toObject(), "Mobile", {});
        Database::commit();
    }

    // History: SQLite `urls` table (times are microseconds since 1601-01-01).
    QTemporaryDir tmp;
    const QString hist = copyToTemp(dir + "/Default/History", tmp);
    if (!hist.isEmpty()) {
        {
            auto h = QSqlDatabase::addDatabase("QSQLITE", "import_hist");
            h.setDatabaseName(hist);
            if (h.open()) {
                QSqlQuery q(h);
                q.exec("SELECT url, title, visit_count, last_visit_time FROM urls ORDER BY last_visit_time DESC LIMIT 5000");
                Database::transaction();
                while (q.next()) {
                    const qint64 secs = q.value(3).toLongLong() / 1000000 - 11644473600LL;
                    Database::exec("INSERT INTO history(url,title,visit_count,last_visit) VALUES(?,?,?,?)"
                                   " ON CONFLICT(url) DO UPDATE SET visit_count=history.visit_count+excluded.visit_count",
                                   {q.value(0), q.value(1), q.value(2), secs});
                    ++rep.history;
                }
                Database::commit();
                h.close();
            }
        }
        QSqlDatabase::removeDatabase("import_hist");
    }
    if (!rep.bookmarks && !rep.history) rep.error = QObject::tr("No %1 data found.").arg(label);
    return rep;
}

ImportReport BrowserImporter::importFirefox(const QString& spaceId) {
    ImportReport rep;
    QDir profiles(roamingAppData() + "/Mozilla/Firefox/Profiles");
    QString places;
    qint64 newest = 0;
    for (const auto& d : profiles.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QFileInfo fi(profiles.filePath(d + "/places.sqlite"));
        if (fi.exists() && fi.lastModified().toSecsSinceEpoch() > newest) {
            newest = fi.lastModified().toSecsSinceEpoch();
            places = fi.absoluteFilePath();
        }
    }
    if (places.isEmpty()) { rep.error = QObject::tr("No Firefox profile found."); return rep; }
    QTemporaryDir tmp;
    const QString copy = copyToTemp(places, tmp);
    if (copy.isEmpty()) { rep.error = QObject::tr("Couldn't read Firefox data (close Firefox and retry)."); return rep; }
    {
        auto db = QSqlDatabase::addDatabase("QSQLITE", "import_ff");
        db.setDatabaseName(copy);
        if (db.open()) {
            auto* ws = Workspace::instance();
            const QString toolbar = ws->addFolder(spaceId, QObject::tr("Firefox Bookmarks")).id;
            ws->markBookmarkRoot(toolbar);
            ++rep.folders;
            QSqlQuery q(db);
            q.exec("SELECT b.title, p.url, parent.title, parent.guid FROM moz_bookmarks b"
                   " JOIN moz_places p ON b.fk = p.id LEFT JOIN moz_bookmarks parent ON b.parent = parent.id"
                   " WHERE b.type = 1 AND p.url NOT LIKE 'place:%'");
            Database::transaction();
            while (q.next()) {
                Database::exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES(?,?,?,?,?)",
                               {q.value(0), q.value(1), q.value(2), "Firefox", QDateTime::currentSecsSinceEpoch()});
                ++rep.bookmarks;
                if (q.value(3).toString() == "toolbar_____") {
                    ws->addPin(spaceId, q.value(0).toString(), q.value(1).toString(), toolbar);
                    ++rep.pins;
                }
            }
            q.exec("SELECT url, title, visit_count, last_visit_date FROM moz_places WHERE last_visit_date IS NOT NULL"
                   " ORDER BY frecency DESC LIMIT 5000");
            while (q.next()) {
                Database::exec("INSERT INTO history(url,title,visit_count,last_visit) VALUES(?,?,?,?)"
                               " ON CONFLICT(url) DO NOTHING",
                               {q.value(0), q.value(1), q.value(2), q.value(3).toLongLong() / 1000000});
                ++rep.history;
            }
            Database::commit();
            db.close();
        }
    }
    QSqlDatabase::removeDatabase("import_ff");
    return rep;
}

} // namespace sb
