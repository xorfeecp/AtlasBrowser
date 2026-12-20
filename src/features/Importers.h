#pragma once
#include <QString>
#include <QStringList>

namespace sb {

struct ImportReport {
    int spaces = 0, folders = 0, pins = 0, bookmarks = 0, history = 0, profiles = 0;
    int cookies = 0, logins = 0;
    QString error;
    QString summary() const;
};

// "Coming from Arc": recreates Spaces (with colours and profiles), pinned
// tabs, pin folders and Favorites from Arc's StorableSidebar.json, and imports
// StorableArchive.json (archived tabs) as bookmarks.
class ArcImporter {
public:
    static QString findSidebarFile();                       // auto-locate Arc's data on Windows
    static ImportReport importSidebar(const QString& path);
    static ImportReport importArchive(const QString& path);
};

// Bookmarks + history from Chromium browsers (Chrome, Edge, Brave) and Firefox.
class BrowserImporter {
public:
    enum Browser { Chrome, Edge, Brave, Firefox };
    static QString name(Browser b);
    static bool available(Browser b);
    static ImportReport import(Browser b, const QString& intoSpaceId);
private:
    static ImportReport importChromium(const QString& userDataDir, const QString& label, const QString& spaceId);
    static ImportReport importFirefox(const QString& spaceId);
};

} // namespace sb
