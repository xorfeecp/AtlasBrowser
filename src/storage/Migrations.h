#pragma once
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>

namespace sb {

// Versioned, additive schema migrations for browser.db (PRAGMA user_version).
//
// Version 1 is the schema the classic Atlas.exe creates (Database::migrate). The redesign only ever *adds* tables and
// indexes on top of it, so the classic build keeps working on the same file: its own migrate() returns early for any
// user_version >= 1 and never touches the new tables.
//
// Before the first step that would change the file, the whole database is copied to <data>\backups\
// (VACUUM INTO, falling back to a checkpoint + file copy). Each step runs in its own transaction; a failing step is
// rolled back, the version stays where it was and the report says why. restore() puts a backup back.
namespace Migrations {

struct Step {
    int toVersion = 0;
    QString name;
    QStringList statements;
};

struct Report {
    int from = 0;
    int to = 0;
    bool ok = true;
    bool changed = false;
    QString backupPath;      // empty when nothing needed migrating
    QString error;
};

QList<Step> steps();                 // every step after version 1, in order
int latestVersion();
int currentVersion(QSqlDatabase db);
// Runs every pending step. dbPath is the file behind `db` (used for the backup name / file-copy fallback).
Report run(QSqlDatabase db, const QString& dbPath, const QString& backupDir);
// Copies the database to backupDir; returns the new file's path or an empty string.
QString backup(QSqlDatabase db, const QString& dbPath, const QString& backupDir, const QString& tag);
// Replaces dbPath with backupPath. The database must be closed.
bool restore(const QString& backupPath, const QString& dbPath, QString* error = nullptr);
// Keeps the newest `keep` backups in backupDir.
void pruneBackups(const QString& backupDir, int keep = 6);

} // namespace Migrations
} // namespace sb
