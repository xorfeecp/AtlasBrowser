#pragma once
#include <QObject>
#include <QHash>
#include <QIcon>
#include <QSet>
#include <QUrl>

class QNetworkAccessManager;

namespace sb {

// Icons for pins/history that have no live tab. Live tabs report favicons via
// WebView2; everything else is fetched once and cached on disk
// (%LOCALAPPDATA%\SearchBrowser\favicons\<host>.png).
class FaviconCache : public QObject {
    Q_OBJECT
public:
    static FaviconCache* instance();
    static bool lettersOnly();   // Settings › "Favicons as letters"
    QIcon icon(const QUrl& url, int px = 16);   // returns a letter tile until the real icon arrives
    void store(const QUrl& url, const QIcon& icon);

signals:
    void updated(const QString& host);

private:
    FaviconCache() = default;
    QString path(const QString& host) const;
    QHash<QString, QIcon> m_mem;
    QSet<QString> m_inflight;
    QNetworkAccessManager* m_net = nullptr;
};

} // namespace sb
