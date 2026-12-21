#pragma once
#include <QString>
#include <QStringList>

namespace sb {

// Local backups (Atlas is local-first: no account, no cloud).
//
// exportTo() writes one JSON file (*.atlasbackup) with bookmarks, history (optional), settings, Spaces, Profiles,
// pins, tab groups, collections, notes, saved sessions, site styles and the extension registry of each profile.
// It never contains passwords, cookies or the saved-password vault: those stay in the Windows-protected profile.
// importFrom() merges a backup into the current data: existing rows are kept, missing ones are added. A snapshot of
// browser.db is taken first, so an import can always be undone from Settings > Backup.
namespace BackupManager {

struct Options {
    bool history = true;
    bool settings = true;
    bool extensions = true;
};

struct Result {
    bool ok = false;
    QString error;
    QString path;            // file written / read
    QString safetySnapshot;  // database copy taken before an import
    int rows = 0;            // rows written or merged
    QStringList tables;
};

QStringList backedUpTables(const Options& o);
Result exportTo(const QString& file, const Options& o = {});
Result importFrom(const QString& file, const Options& o = {});
QString suggestedFileName();

} // namespace BackupManager
} // namespace sb
