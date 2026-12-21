#pragma once
#include <QObject>
#include <QTimer>

class QNetworkAccessManager;

namespace sb {

// Keeps Live Folders fresh: fetches each folder's RSS/Atom feed on a timer,
// auto-discovers the feed when given a normal web page, and stores new items
// (with unread state) in SQLite.
class LiveFolderWorker : public QObject {
    Q_OBJECT
public:
    explicit LiveFolderWorker(QObject* parent = nullptr);
    void start();
    void stop() { m_timer.stop(); }          // Zen mode: no RSS polling
    void refresh(const QString& folderId);
    void refreshAll();

private:
    void fetch(const QString& folderId, const QUrl& url, int hops);
    int parseFeed(const QString& folderId, const QByteArray& xml);
    QNetworkAccessManager* m_net;
    QTimer m_timer;
};

} // namespace sb
