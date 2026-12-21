#include "app/BackupManager.h"
#include "app/Paths.h"
#include "storage/Database.h"
#include "storage/Migrations.h"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSqlQuery>
#include <QSqlRecord>

namespace sb::BackupManager {

static const char* kFormat = "atlas-backup";

// Settings that describe this machine or this run, not the user's preferences: never carried between installs.
static bool skipSetting(const QString& key) {
    static const QStringList prefixes{"edition.pending", "updates.staged", "perf.", "diag.consent", "window."};
    for (const auto& p : prefixes) if (key.startsWith(p)) return true;
    return false;
}

QStringList backedUpTables(const Options& o) {
    QStringList t{"profiles", "spaces", "pin_folders", "pins", "tab_groups", "bookmarks", "bookmark_meta",
                  "collections", "collection_items", "notes", "saved_sessions", "tasks", "site_css", "hide_rules",
                  "site_zoom", "search_engines", "translate_rules", "site_permissions", "workflows"};
    if (o.history) t << "history";
    if (o.settings) t << "settings";
    return t;
}

static bool tableExists(const QString& name) {
    return Database::scalar("SELECT count(*) FROM sqlite_master WHERE type='table' AND name=?", {name}).toInt() > 0;
}

QString suggestedFileName() {
    return QStringLiteral("Atlas backup %1.atlasbackup").arg(QDate::currentDate().toString("yyyy-MM-dd"));
}

Result exportTo(const QString& file, const Options& o) {
    Result r;
    r.path = file;
    QJsonObject tables;
    for (const QString& t : backedUpTables(o)) {
        if (!tableExists(t)) continue;
        QJsonArray rows;
        QSqlQuery q = Database::exec("SELECT * FROM " + t);
        while (q.next()) {
            const QSqlRecord rec = q.record();
            QJsonObject row;
            for (int i = 0; i < rec.count(); ++i) row.insert(rec.fieldName(i), QJsonValue::fromVariant(q.value(i)));
            if (t == "settings" && skipSetting(row.value("key").toString())) continue;
            rows.append(row);
        }
        r.rows += rows.size();
        r.tables << t;
        tables.insert(t, rows);
    }
    QJsonObject ext;
    if (o.extensions) {
        // <data>\{Profiles,Workspaces}\<id>\atlas_extensions.json: which unpacked folders each profile loads.
        for (const char* dir : {"Profiles", "Workspaces"}) {
            QDir base(Paths::dataRoot() + "/" + dir);
            for (const QString& id : base.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
                QFile f(base.filePath(id + "/atlas_extensions.json"));
                if (f.open(QIODevice::ReadOnly))
                    ext.insert(QLatin1String(dir) + "/" + id, QJsonDocument::fromJson(f.readAll()).object());
            }
        }
    }
    QJsonObject root{{"format", kFormat}, {"formatVersion", 1},
                     {"created", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                     {"schemaVersion", Migrations::currentVersion(Database::db())},
                     {"tables", tables}, {"extensionRegistries", ext}};
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly)) { r.error = f.errorString(); return r; }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) { r.error = f.errorString(); return r; }
    r.ok = true;
    return r;
}

Result importFrom(const QString& file, const Options& o) {
    Result r;
    r.path = file;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { r.error = f.errorString(); return r; }
    QJsonParseError pe{};
    const QJsonObject root = QJsonDocument::fromJson(f.readAll(), &pe).object();
    if (pe.error != QJsonParseError::NoError || root.value("format").toString() != kFormat) {
        r.error = QStringLiteral("This file isn't an Atlas backup.");
        return r;
    }
    r.safetySnapshot = Migrations::backup(Database::db(), Paths::dataRoot() + "/browser.db", Paths::backupsDir(), "before-import");
    if (r.safetySnapshot.isEmpty()) { r.error = QStringLiteral("Couldn't snapshot the current data first, so nothing was imported."); return r; }

    const QJsonObject tables = root.value("tables").toObject();
    const QStringList allowed = backedUpTables(o);
    Database::transaction();
    for (auto it = tables.begin(); it != tables.end(); ++it) {
        const QString t = it.key();
        if (!allowed.contains(t) || !tableExists(t)) continue;
        // Only columns this database has (a newer backup may carry more).
        QSqlRecord cols = Database::db().record(t);
        for (const auto& v : it.value().toArray()) {
            const QJsonObject row = v.toObject();
            if (t == "settings" && skipSetting(row.value("key").toString())) continue;
            QStringList names, marks;
            QVariantList vals;
            for (auto c = row.begin(); c != row.end(); ++c) {
                if (cols.indexOf(c.key()) < 0) continue;
                // Bookmarks and history rows are matched on their content below, not on their numeric id.
                if ((t == "bookmarks") && c.key() == "id") continue;
                names << c.key();
                marks << "?";
                vals << c.value().toVariant();
            }
            if (names.isEmpty()) continue;
            if (t == "bookmarks" &&
                Database::scalar("SELECT count(*) FROM bookmarks WHERE url=? AND IFNULL(folder,'')=IFNULL(?, '')",
                                 {row.value("url").toString(), row.value("folder").toVariant()}).toInt() > 0)
                continue;
            QSqlQuery q = Database::exec(QStringLiteral("INSERT OR IGNORE INTO %1(%2) VALUES(%3)")
                                             .arg(t, names.join(','), marks.join(',')), vals);
            if (q.numRowsAffected() > 0) ++r.rows;
        }
        r.tables << t;
    }
    Database::commit();

    if (o.extensions) {
        const QJsonObject ext = root.value("extensionRegistries").toObject();
        for (auto it = ext.begin(); it != ext.end(); ++it) {
            // Keys are "Profiles/<id>" or "Workspaces/<id>" (where Engine::profileDir keeps that profile's data).
            const QString rel = it.key();
            if (!(rel.startsWith("Profiles/") || rel.startsWith("Workspaces/")) || rel.contains("..")) continue;
            const QString dir = Paths::dataRoot() + "/" + rel;
            QDir().mkpath(dir);
            QFile rf(dir + "/atlas_extensions.json");
            QJsonObject current;
            if (rf.open(QIODevice::ReadOnly)) { current = QJsonDocument::fromJson(rf.readAll()).object(); rf.close(); }
            const QJsonObject incoming = it.value().toObject();
            for (auto e = incoming.begin(); e != incoming.end(); ++e) if (!current.contains(e.key())) current.insert(e.key(), e.value());
            QSaveFile out(dir + "/atlas_extensions.json");
            if (out.open(QIODevice::WriteOnly)) { out.write(QJsonDocument(current).toJson()); out.commit(); }
        }
    }
    r.ok = true;
    return r;
}

} // namespace sb::BackupManager
