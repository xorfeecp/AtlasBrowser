#include "features/Updater.h"
#include "storage/Database.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>

#ifndef SB_COMMIT
#define SB_COMMIT ""
#endif

namespace sb {

Updater::Updater(QObject* parent) : QObject(parent), m_net(new QNetworkAccessManager(this)) {
    m_timer.setInterval(6 * 3600 * 1000);
    connect(&m_timer, &QTimer::timeout, this, &Updater::checkNow);
}

QString Updater::buildCommit() { return QString::fromLatin1(SB_COMMIT).trimmed().toLower(); }

void Updater::start() {
    if (buildCommit().isEmpty() || !Database::setting("updates.check", true).toBool()) return;   // local builds don't nag
    QTimer::singleShot(20 * 1000, this, &Updater::checkNow);
    m_timer.start();
}

void Updater::checkNow() {
    QNetworkRequest req(QUrl("https://api.github.com/repos/xorfeecp/SearchBrowser/releases/tags/latest"));
    req.setHeader(QNetworkRequest::UserAgentHeader, "Atlas-Updater");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(15000);
    QNetworkReply* r = m_net->get(req);
    connect(r, &QNetworkReply::finished, this, [this, r] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) return;
        const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        const auto m = QRegularExpression("\\b([0-9a-f]{40})\\b").match(o.value("body").toString().toLower());
        if (!m.hasMatch()) return;
        const QString latest = m.captured(1);
        const QString mine = buildCommit();
        if (mine.isEmpty() || latest.startsWith(mine) || mine.startsWith(latest)) return;
        QUrl dl(o.value("html_url").toString());
        // The classic build always takes its own installer (the redesign is published separately).
        for (const auto& a : o.value("assets").toArray()) {
            const QJsonObject ao = a.toObject();
            if (ao.value("name").toString().compare("Atlas-Setup.exe", Qt::CaseInsensitive) == 0) { dl = QUrl(ao.value("browser_download_url").toString()); break; }
        }
        emit updateAvailable(latest.left(7), dl);
    });
}

} // namespace sb
