#pragma once
#include <QString>
#include <QVariant>
#include <QVariantList>
#include <QSqlDatabase>
#include <QSqlQuery>
#include "storage/Migrations.h"

namespace sb {

// Thin wrapper over %LOCALAPPDATA%\Atlas\browser.db (Qt SQLite driver).
// Everything persistent lives here: profiles, spaces, pins, pin folders, live
// feeds, tab groups, session, per-site CSS, hide rules, zoom, search engines,
// bookmarks, history, translation rules and settings.
class Database {
public:
    static bool open(QString* error);
    static QSqlDatabase db();

    // Run a statement with positional (?) bindings. Returns the executed query.
    static QSqlQuery exec(const QString& sql, const QVariantList& args = {});
    static QVariant scalar(const QString& sql, const QVariantList& args = {}, const QVariant& fallback = {});
    static bool transaction();
    static bool commit();

    // Key/value settings
    static QVariant setting(const QString& key, const QVariant& fallback = {});
    static void setSetting(const QString& key, const QVariant& value);

    static QString newId(); // short random id for rows

    // Result of the schema migration run at open() (backup path, versions, error).
    static const Migrations::Report& migrationReport() { return s_report; }
    static Migrations::Report runMigrations();
    static void close();

private:
    static void migrate();
    static void createBaseSchema();
    static Migrations::Report s_report;
};

} // namespace sb
