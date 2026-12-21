#pragma once
#include <QString>
#include <QColor>
#include <QDateTime>

namespace sb {

struct Profile {
    QString id;
    QString name;
    QColor color;
};

struct Space {
    QString id;
    QString name;
    QColor color;
    QString profileId;
    int position = 0;
    QString splitJson;   // persisted split layout for this space
};

struct PinFolder {
    QString id;
    QString spaceId;
    QString parentId;    // empty == top-level
    QString name;
    bool collapsed = false;
    int position = 0;
    QString feedUrl;     // non-empty => Live Folder
    qint64 lastFetch = 0;
    bool isLive() const { return !feedUrl.isEmpty(); }
};

struct Pin {
    QString id;
    QString spaceId;
    QString folderId;
    QString title;
    QString url;
    int position = 0;
    bool favorite = false; // shown in the top icon grid
};

struct TabGroup {
    QString id;
    QString spaceId;
    QString name;
    QColor color;
    bool collapsed = false;
    int position = 0;
};

struct FeedItem {
    qint64 id = 0;
    QString folderId;
    QString title;
    QString url;
    qint64 published = 0;
    bool read = false;
};

struct SearchEngine {
    QString id;
    QString name;
    QString keyword;          // "yt", "gh", "w" ... (site shortcuts)
    QString urlTemplate;      // https://www.youtube.com/results?search_query=%s
    QString suggestTemplate;  // OpenSearch JSON endpoint, %s = query
    bool isDefault = false;
};

} // namespace sb
