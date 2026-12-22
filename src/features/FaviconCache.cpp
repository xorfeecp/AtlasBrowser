#include "features/FaviconCache.h"
#include <QDateTime>
#include "storage/Database.h"
#include "core/Engine.h"
#include "ui/Theme.h"
#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPixmap>
#include <QCryptographicHash>

namespace sb {

FaviconCache* FaviconCache::instance() {
    static FaviconCache* f = new FaviconCache;
    return f;
}

QString FaviconCache::path(const QString& host) const {
    QDir d(Engine::dataRoot() + "/favicons");
    d.mkpath(".");
    return d.filePath(host + ".png");
}

static QColor hostColor(const QString& host) {
    const QByteArray h = QCryptographicHash::hash(host.toUtf8(), QCryptographicHash::Md5);
    return QColor::fromHsl(quint8(h[0]) * 360 / 256, 110, 135);
}

bool FaviconCache::lettersOnly() {
    static int cached = -1; static qint64 at = 0;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (cached < 0 || now - at > 1500) { cached = Database::setting("ui.letterFavicons", false).toBool() ? 1 : 0; at = now; }
    return cached == 1;
}

QIcon FaviconCache::icon(const QUrl& url, int px) {
    QString host = url.host().toLower();
    if (host.startsWith("www.")) host = host.mid(4);
    if (host.isEmpty()) return Theme::instance()->glyph(Theme::Globe, px, Theme::instance()->muted());
    if (lettersOnly()) return Theme::letterIcon(host, hostColor(host), px);
    if (auto it = m_mem.constFind(host); it != m_mem.constEnd()) return *it;

    QPixmap pm;
    if (pm.load(path(host))) {
        QIcon ic(pm);
        m_mem.insert(host, ic);
        return ic;
    }
    if (!m_inflight.contains(host)) {
        m_inflight.insert(host);
        if (!m_net) m_net = new QNetworkAccessManager(this);
        // Ask the site itself (no third-party favicon service: nothing leaks to anyone else).
        QNetworkRequest req(QUrl("https://" + url.host() + "/favicon.ico"));
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        auto* reply = m_net->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, host] {
            reply->deleteLater();
            m_inflight.remove(host);
            QPixmap p;
            if (reply->error() == QNetworkReply::NoError && p.loadFromData(reply->readAll()) && p.width() > 1) {
                p.save(path(host), "PNG");
                m_mem.insert(host, QIcon(p));
                emit updated(host);
            }
        });
    }
    return Theme::instance()->glyph(Theme::Globe, px, Theme::instance()->muted());   // until the site's own icon arrives
}

void FaviconCache::store(const QUrl& url, const QIcon& icon) {
    QString host = url.host().toLower();
    if (host.startsWith("www.")) host = host.mid(4);
    if (host.isEmpty() || icon.isNull()) return;
    const bool had = QFile::exists(path(host));
    m_mem.insert(host, icon);
    if (!had) icon.pixmap(32, 32).save(path(host), "PNG");
}

} // namespace sb
