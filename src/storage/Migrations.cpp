#include "storage/Migrations.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <algorithm>

namespace sb::Migrations {

QList<Step> steps() {
    return {
        {2, QStringLiteral("redesign: productivity data"), {
            // Extra bookmark data (favourites, tags, collection) kept beside the classic bookmarks table.
            "CREATE TABLE IF NOT EXISTS bookmark_meta(bookmark_id INTEGER PRIMARY KEY, favorite INTEGER DEFAULT 0,"
            " tags TEXT DEFAULT '', note TEXT DEFAULT '')",
            "CREATE TABLE IF NOT EXISTS collections(id TEXT PRIMARY KEY, name TEXT NOT NULL, color TEXT,"
            " position INTEGER DEFAULT 0, created INTEGER)",
            "CREATE TABLE IF NOT EXISTS collection_items(id INTEGER PRIMARY KEY AUTOINCREMENT, collection_id TEXT NOT NULL,"
            " title TEXT, url TEXT, note TEXT DEFAULT '', added INTEGER)",
            "CREATE INDEX IF NOT EXISTS idx_collection_items ON collection_items(collection_id)",
            "CREATE TABLE IF NOT EXISTS notes(id TEXT PRIMARY KEY, title TEXT, body TEXT, url TEXT, tags TEXT DEFAULT '',"
            " created INTEGER, updated INTEGER)",
            "CREATE TABLE IF NOT EXISTS saved_sessions(id TEXT PRIMARY KEY, name TEXT NOT NULL, space_id TEXT,"
            " tabs_json TEXT, created INTEGER)",
            "CREATE TABLE IF NOT EXISTS download_history(id TEXT PRIMARY KEY, name TEXT, path TEXT, url TEXT, mime TEXT,"
            " bytes INTEGER DEFAULT 0, state TEXT, started INTEGER, finished INTEGER)",
            "CREATE INDEX IF NOT EXISTS idx_download_history ON download_history(started DESC)",
            "CREATE TABLE IF NOT EXISTS tasks(id TEXT PRIMARY KEY, text TEXT NOT NULL, done INTEGER DEFAULT 0,"
            " day TEXT, position INTEGER DEFAULT 0)",
            "CREATE TABLE IF NOT EXISTS site_permissions(host TEXT NOT NULL, kind TEXT NOT NULL, state TEXT NOT NULL,"
            " PRIMARY KEY(host, kind))",
            "CREATE INDEX IF NOT EXISTS idx_history_title ON history(title)",
        }},
        {3, QStringLiteral("redesign: workflows"), {
            "CREATE TABLE IF NOT EXISTS workflows(id TEXT PRIMARY KEY, name TEXT NOT NULL, steps_json TEXT NOT NULL,"
            " shortcut TEXT DEFAULT '', position INTEGER DEFAULT 0)",
        }},
        {4, QStringLiteral("one bookmark store: favourites and tags on bookmark pins"), {
            // Library favourites / tags now belong to the bookmarks themselves (pins inside bookmark roots), the same
            // store the star, the bookmarks popover, the sidebar and Ctrl+K use. Existing marks move over by address.
            "CREATE TABLE IF NOT EXISTS pin_meta(pin_id TEXT PRIMARY KEY, favorite INTEGER DEFAULT 0, tags TEXT DEFAULT '',"
            " added INTEGER DEFAULT 0)",
            "INSERT OR IGNORE INTO pin_meta(pin_id,favorite,tags,added)"
            " SELECT p.id, MAX(COALESCE(m.favorite,0)), MAX(COALESCE(m.tags,'')), MAX(COALESCE(b.created,0))"
            " FROM pins p JOIN bookmarks b ON b.url = p.url JOIN bookmark_meta m ON m.bookmark_id = b.id"
            " WHERE COALESCE(m.favorite,0) <> 0 OR COALESCE(m.tags,'') <> '' GROUP BY p.id",
        }},
    };
}

int latestVersion() {
    int v = 1;
    for (const auto& s : steps()) v = std::max(v, s.toVersion);
    return v;
}

int currentVersion(QSqlDatabase db) {
    QSqlQuery q(db);
    if (q.exec("PRAGMA user_version") && q.next()) return q.value(0).toInt();
    return 0;
}

static QString sqlQuote(QString s) { return "'" + s.replace('\'', "''") + "'"; }

QString backup(QSqlDatabase db, const QString& dbPath, const QString& backupDir, const QString& tag) {
    QDir().mkpath(backupDir);
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss-zzz");
    const QString out = QDir(backupDir).filePath(QStringLiteral("browser-%1-%2.db").arg(tag, stamp));
    {
        QSqlQuery q(db);
        if (q.exec("VACUUM INTO " + sqlQuote(QDir::fromNativeSeparators(out)))) return QFileInfo::exists(out) ? out : QString();
    }
    // Older SQLite: flush the WAL into the main file, then copy it.
    QSqlQuery cp(db);
    cp.exec("PRAGMA wal_checkpoint(TRUNCATE)");
    if (!dbPath.isEmpty() && QFile::copy(dbPath, out)) return out;
    return {};
}

Report run(QSqlDatabase db, const QString& dbPath, const QString& backupDir) {
    Report r;
    r.from = currentVersion(db);
    r.to = r.from;
    if (r.from < 1) {                       // the base schema is created by Database::migrate first
        r.ok = false;
        r.error = QStringLiteral("database has no base schema (user_version %1)").arg(r.from);
        return r;
    }
    QList<Step> pending;
    for (const auto& s : steps()) if (s.toVersion > r.from) pending << s;
    if (pending.isEmpty()) return r;

    r.backupPath = backup(db, dbPath, backupDir, QStringLiteral("v%1").arg(r.from));
    if (r.backupPath.isEmpty()) {
        r.ok = false;
        r.error = QStringLiteral("couldn't back up browser.db before migrating; nothing was changed");
        return r;
    }
    for (const Step& s : pending) {
        if (!db.transaction()) { r.ok = false; r.error = db.lastError().text(); break; }
        bool ok = true;
        for (const QString& sql : s.statements) {
            QSqlQuery q(db);
            if (!q.exec(sql)) { ok = false; r.error = QStringLiteral("%1: %2").arg(s.name, q.lastError().text()); break; }
        }
        if (ok) {
            QSqlQuery v(db);
            ok = v.exec(QStringLiteral("PRAGMA user_version=%1").arg(s.toVersion));
            if (!ok) r.error = v.lastError().text();
        }
        if (!ok) { db.rollback(); r.ok = false; break; }
        if (!db.commit()) { db.rollback(); r.ok = false; r.error = db.lastError().text(); break; }
        r.to = s.toVersion;
        r.changed = true;
    }
    pruneBackups(backupDir);
    return r;
}

bool restore(const QString& backupPath, const QString& dbPath, QString* error) {
    if (!QFileInfo::exists(backupPath)) { if (error) *error = "backup not found"; return false; }
    const QString aside = dbPath + ".before-restore";
    QFile::remove(aside);
    if (QFileInfo::exists(dbPath) && !QFile::rename(dbPath, aside)) { if (error) *error = "database is in use"; return false; }
    QFile::remove(dbPath + "-wal");
    QFile::remove(dbPath + "-shm");
    if (!QFile::copy(backupPath, dbPath)) {
        QFile::rename(aside, dbPath);
        if (error) *error = "couldn't copy the backup";
        return false;
    }
    return true;
}

void pruneBackups(const QString& backupDir, int keep) {
    QDir d(backupDir);
    auto files = d.entryInfoList({"browser-*.db"}, QDir::Files, QDir::Time);   // newest first
    for (int i = keep; i < files.size(); ++i) QFile::remove(files[i].absoluteFilePath());
}

} // namespace sb::Migrations
