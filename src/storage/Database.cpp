#include "storage/Database.h"
#include "app/Paths.h"
#include "storage/Migrations.h"
#include <QSqlError>
#include <QUuid>
#include <QDebug>

namespace sb {

static const char* kConn = "sb_main";
Migrations::Report Database::s_report;

QSqlDatabase Database::db() { return QSqlDatabase::database(kConn); }

bool Database::open(QString* error) {
    auto d = QSqlDatabase::addDatabase("QSQLITE", kConn);
    d.setDatabaseName(Paths::dataRoot() + "/browser.db");
    if (!d.open()) {
        if (error) *error = d.lastError().text();
        return false;
    }
    exec("PRAGMA journal_mode=WAL");
    exec("PRAGMA synchronous=NORMAL");
    exec("PRAGMA foreign_keys=ON");
    migrate();
    return true;
}

QSqlQuery Database::exec(const QString& sql, const QVariantList& args) {
    QSqlQuery q(db());
    q.prepare(sql);
    for (const auto& a : args) q.addBindValue(a);
    if (!q.exec()) qWarning() << "SQL error:" << q.lastError().text() << "\n  in:" << sql;
    return q;
}

QVariant Database::scalar(const QString& sql, const QVariantList& args, const QVariant& fallback) {
    auto q = exec(sql, args);
    return q.next() ? q.value(0) : fallback;
}

void Database::close() {
    { auto d = db(); if (d.isOpen()) d.close(); }
    QSqlDatabase::removeDatabase(kConn);
}

bool Database::transaction() { return db().transaction(); }
bool Database::commit() { return db().commit(); }

QVariant Database::setting(const QString& key, const QVariant& fallback) {
    return scalar("SELECT value FROM settings WHERE key=?", {key}, fallback);
}

void Database::setSetting(const QString& key, const QVariant& value) {
    exec("INSERT INTO settings(key,value) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET value=excluded.value",
         {key, value});
}

QString Database::newId() {
    return QUuid::createUuid().toString(QUuid::Id128).left(12);
}

void Database::migrate() {
    const int version = scalar("PRAGMA user_version").toInt();
    if (version < 1) createBaseSchema();
    s_report = runMigrations();
}

void Database::createBaseSchema() {
    // Version 1: exactly the schema the classic Atlas.exe creates, so both builds can open the same file.

    const char* schema[] = {
        "CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY, value TEXT)",
        "CREATE TABLE IF NOT EXISTS profiles(id TEXT PRIMARY KEY, name TEXT NOT NULL, color TEXT, position INTEGER DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS spaces(id TEXT PRIMARY KEY, name TEXT NOT NULL, color TEXT, profile_id TEXT NOT NULL,"
        " position INTEGER DEFAULT 0, split_json TEXT)",
        "CREATE TABLE IF NOT EXISTS pin_folders(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, parent_id TEXT, name TEXT,"
        " collapsed INTEGER DEFAULT 0, position INTEGER DEFAULT 0, feed_url TEXT, last_fetch INTEGER DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS pins(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, folder_id TEXT, title TEXT, url TEXT,"
        " position INTEGER DEFAULT 0, favorite INTEGER DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS tab_groups(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, name TEXT, color TEXT,"
        " collapsed INTEGER DEFAULT 0, position INTEGER DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS open_tabs(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, group_id TEXT, url TEXT,"
        " title TEXT, position INTEGER DEFAULT 0, keep_awake INTEGER DEFAULT 0, active INTEGER DEFAULT 0, pin_id TEXT)",
        "CREATE TABLE IF NOT EXISTS feed_items(id INTEGER PRIMARY KEY AUTOINCREMENT, folder_id TEXT NOT NULL, guid TEXT,"
        " title TEXT, url TEXT, published INTEGER, is_read INTEGER DEFAULT 0, UNIQUE(folder_id, guid))",
        "CREATE TABLE IF NOT EXISTS site_css(host TEXT PRIMARY KEY, css TEXT)",
        "CREATE TABLE IF NOT EXISTS hide_rules(id INTEGER PRIMARY KEY AUTOINCREMENT, host TEXT NOT NULL, selector TEXT NOT NULL,"
        " created INTEGER)",
        "CREATE TABLE IF NOT EXISTS site_zoom(host TEXT PRIMARY KEY, zoom REAL)",
        "CREATE TABLE IF NOT EXISTS search_engines(id TEXT PRIMARY KEY, name TEXT, keyword TEXT UNIQUE, url_template TEXT,"
        " suggest_template TEXT, is_default INTEGER DEFAULT 0, position INTEGER DEFAULT 0)",
        "CREATE TABLE IF NOT EXISTS bookmarks(id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, url TEXT, folder TEXT,"
        " source TEXT, created INTEGER)",
        "CREATE TABLE IF NOT EXISTS history(url TEXT PRIMARY KEY, title TEXT, visit_count INTEGER DEFAULT 1, last_visit INTEGER)",
        "CREATE INDEX IF NOT EXISTS idx_history_visit ON history(last_visit DESC)",
        "CREATE TABLE IF NOT EXISTS translate_rules(kind TEXT, value TEXT, PRIMARY KEY(kind, value))",
        "PRAGMA user_version=1",
    };
    transaction();
    for (const char* s : schema) exec(QString::fromLatin1(s));
    commit();
}

Migrations::Report Database::runMigrations() {
    // Additive redesign tables (v2+), with an automatic backup to <data>\backups first.
    return Migrations::run(db(), Paths::dataRoot() + "/browser.db", Paths::backupsDir());
}

} // namespace sb
