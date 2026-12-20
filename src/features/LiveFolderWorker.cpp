#include "features/LiveFolderWorker.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include <QDateTime>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <algorithm>

namespace sb {

LiveFolderWorker::LiveFolderWorker(QObject* parent) : QObject(parent), m_net(new QNetworkAccessManager(this)) {
    connect(&m_timer, &QTimer::timeout, this, &LiveFolderWorker::refreshAll);
    connect(Workspace::instance(), &Workspace::pinsChanged, this, [this] {
        // A new live folder (never fetched) gets its first items right away.
        for (const auto& f : Workspace::instance()->liveFolders())
            if (f.lastFetch == 0) refresh(f.id);
    });
}

void LiveFolderWorker::start() {
    const int minutes = std::max(5, Database::setting("feeds.minutes", 30).toInt());
    m_timer.start(minutes * 60 * 1000);
    QTimer::singleShot(4000, this, &LiveFolderWorker::refreshAll); // after startup settles
}

void LiveFolderWorker::refreshAll() {
    for (const auto& f : Workspace::instance()->liveFolders()) refresh(f.id);
}

void LiveFolderWorker::refresh(const QString& folderId) {
    PinFolder f = Workspace::instance()->folder(folderId);
    if (!f.isLive()) return;
    f.lastFetch = QDateTime::currentSecsSinceEpoch(); // mark immediately: avoids refetch loops
    Workspace::instance()->updateFolder(f);
    fetch(folderId, QUrl(f.feedUrl), 0);
}

void LiveFolderWorker::fetch(const QString& folderId, const QUrl& url, int hops) {
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 SearchBrowser/" SB_VERSION);
    req.setRawHeader("Accept", "application/rss+xml, application/atom+xml, application/xml;q=0.9, text/html;q=0.5");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto* reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, folderId, url, hops] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) return;
        const QByteArray body = reply->readAll();
        const QString type = reply->header(QNetworkRequest::ContentTypeHeader).toString();
        const bool html = type.contains("html") || body.left(512).toLower().contains("<!doctype html");
        if (html && hops == 0) {
            // Feed auto-discovery: <link rel="alternate" type="application/rss+xml" href="...">
            static const QRegularExpression link(
                R"(<link[^>]+type=["']application/(rss|atom)\+xml["'][^>]*>)", QRegularExpression::CaseInsensitiveOption);
            static const QRegularExpression href(R"(href=["']([^"']+)["'])", QRegularExpression::CaseInsensitiveOption);
            const auto m = link.match(QString::fromUtf8(body));
            if (m.hasMatch()) {
                const auto h = href.match(m.captured(0));
                if (h.hasMatch()) {
                    const QUrl feed = url.resolved(QUrl(h.captured(1)));
                    PinFolder f = Workspace::instance()->folder(folderId);
                    f.feedUrl = feed.toString();
                    Workspace::instance()->updateFolder(f);   // remember the real feed URL
                    fetch(folderId, feed, hops + 1);
                }
            }
            return;
        }
        if (parseFeed(folderId, body) >= 0) emit Workspace::instance()->feedChanged(folderId);
    });
}

static qint64 parseDate(const QString& s) {
    QDateTime d = QDateTime::fromString(s.trimmed(), Qt::RFC2822Date);
    if (!d.isValid()) d = QDateTime::fromString(s.trimmed(), Qt::ISODate);
    if (!d.isValid()) d = QDateTime::fromString(s.trimmed(), Qt::ISODateWithMs);
    return d.isValid() ? d.toSecsSinceEpoch() : QDateTime::currentSecsSinceEpoch();
}

int LiveFolderWorker::parseFeed(const QString& folderId, const QByteArray& xml) {
    QXmlStreamReader r(xml);
    struct Item { QString title, link, guid, date; };
    QList<Item> items;
    Item cur;
    bool inItem = false;
    while (!r.atEnd()) {
        r.readNext();
        const QString name = r.name().toString().toLower();
        if (r.isStartElement()) {
            if (name == "item" || name == "entry") { inItem = true; cur = {}; }
            else if (inItem && name == "title") cur.title = r.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            else if (inItem && name == "link") {
                const auto rel = r.attributes().value("rel").toString();
                const auto href = r.attributes().value("href").toString();
                if (!href.isEmpty()) { if (rel.isEmpty() || rel == "alternate") cur.link = href; }
                else cur.link = r.readElementText().trimmed();
            }
            else if (inItem && (name == "guid" || name == "id")) cur.guid = r.readElementText().trimmed();
            else if (inItem && (name == "pubdate" || name == "published" || name == "updated" || name == "date"))
                { if (cur.date.isEmpty()) cur.date = r.readElementText(); }
        } else if (r.isEndElement() && (name == "item" || name == "entry")) {
            inItem = false;
            if (cur.guid.isEmpty()) cur.guid = cur.link;
            if (!cur.link.isEmpty()) items.push_back(cur);
        }
    }
    if (r.hasError() && items.isEmpty()) return -1;

    int added = 0;
    Database::transaction();
    for (const auto& it : items) {
        auto q = Database::exec("INSERT OR IGNORE INTO feed_items(folder_id,guid,title,url,published) VALUES(?,?,?,?,?)",
                                {folderId, it.guid, it.title.isEmpty() ? it.link : it.title, it.link, parseDate(it.date)});
        added += q.numRowsAffected() > 0 ? 1 : 0;
    }
    // Keep the newest 100 per folder.
    Database::exec("DELETE FROM feed_items WHERE folder_id=? AND id NOT IN (SELECT id FROM feed_items WHERE folder_id=?"
                   " ORDER BY published DESC, id DESC LIMIT 100)", {folderId, folderId});
    Database::commit();
    return added;
}

} // namespace sb
