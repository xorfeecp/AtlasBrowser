#include "app/UpdateManager.h"
#include "app/Paths.h"
#include "storage/Database.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>

#ifndef SB_COMMIT
#define SB_COMMIT ""
#endif

namespace sb {

static const char* kRelease = "https://api.github.com/repos/xorfeecp/SearchBrowser/releases/tags/redesign-latest";
static const char* kAsset = "Atlas-Redesign-Setup.exe";
static constexpr int kDeadlineDays = 3;

UpdateManager::UpdateManager(QObject* parent) : QObject(parent), m_net(new QNetworkAccessManager(this)) {
    m_timer.setInterval(6 * 3600 * 1000);
    connect(&m_timer, &QTimer::timeout, this, [this] { checkNow(false); });
}

QString UpdateManager::buildCommit() { return QString::fromLatin1(SB_COMMIT).trimmed().toLower(); }

void UpdateManager::start() {
    if (buildCommit().isEmpty() || !Database::setting("updates.check", true).toBool()) return;   // local builds don't nag
    QTimer::singleShot(25 * 1000, this, [this] { checkNow(false); });
    m_timer.start();
    // Re-evaluate the deadline every hour (a notice dismissed with Later stages the update once it passes).
    auto* hourly = new QTimer(this);
    hourly->setInterval(3600 * 1000);
    connect(hourly, &QTimer::timeout, this, &UpdateManager::tick);
    hourly->start();
}

void UpdateManager::checkNow(bool userInitiated) {
    if (buildCommit().isEmpty()) {
        emit checkFailed(tr("This is a local build, so it isn't updated automatically."), userInitiated);
        return;
    }
    QNetworkRequest req{QUrl(QString::fromLatin1(kRelease))};
    req.setHeader(QNetworkRequest::UserAgentHeader, "Atlas-Updater");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(15000);
    QNetworkReply* r = m_net->get(req);
    connect(r, &QNetworkReply::finished, this, [this, r, userInitiated] {
        r->deleteLater();
        if (r->error() != QNetworkReply::NoError) { emit checkFailed(r->errorString(), userInitiated); return; }
        const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        const auto m = QRegularExpression("\\b([0-9a-f]{40})\\b").match(o.value("body").toString().toLower());
        if (!m.hasMatch()) { emit checkFailed(tr("The release has no build information."), userInitiated); return; }
        const QString latest = m.captured(1);
        const QString mine = buildCommit();
        if (latest.startsWith(mine) || mine.startsWith(latest)) { m_info = {}; emit upToDate(userInitiated); return; }
        Info info;
        info.commit = latest;
        for (const auto& a : o.value("assets").toArray()) {
            const QJsonObject ao = a.toObject();
            if (ao.value("name").toString().compare(QLatin1String(kAsset), Qt::CaseInsensitive) != 0) continue;
            info.installerUrl = QUrl(ao.value("browser_download_url").toString());
            const QString digest = ao.value("digest").toString();
            if (digest.startsWith("sha256:")) info.sha256 = digest.mid(7).toLower();
        }
        if (!info.installerUrl.isValid()) { emit checkFailed(tr("The release has no installer yet."), userInitiated); return; }
        const QString seenKey = "updates.firstSeen." + latest.left(12);
        qint64 seen = Database::setting(seenKey).toLongLong();
        if (!seen) { seen = QDateTime::currentSecsSinceEpoch(); Database::setSetting(seenKey, seen); }
        info.deadline = QDateTime::fromSecsSinceEpoch(seen).addDays(kDeadlineDays);
        info.version = QStringLiteral("%1 (%2)").arg(QCoreApplication::applicationVersion(), latest.left(7));
        m_info = info;
        fetchNotes();
    });
}

void UpdateManager::fetchNotes() {
    QNetworkRequest req{QUrl(QStringLiteral("https://api.github.com/repos/xorfeecp/SearchBrowser/commits/%1").arg(m_info.commit))};
    req.setHeader(QNetworkRequest::UserAgentHeader, "Atlas-Updater");
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(15000);
    QNetworkReply* r = m_net->get(req);
    connect(r, &QNetworkReply::finished, this, [this, r] {
        r->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        QStringList lines = o.value("commit").toObject().value("message").toString().split('\n');
        QStringList keep;
        for (QString l : lines) {
            l = l.trimmed();
            if (l.isEmpty() || l.startsWith("Co-Authored-By", Qt::CaseInsensitive)) continue;
            keep << l;
            if (keep.size() == 4) break;
        }
        m_info.notes = keep.isEmpty() ? tr("Improvements and fixes.") : keep.join('\n');
        if (QDateTime::currentDateTime() >= m_info.deadline) download(false);   // past the deadline: stage quietly
        else emit updateAvailable();
    });
}

void UpdateManager::tick() {
    if (hasUpdate() && !m_downloading && QDateTime::currentDateTime() >= m_info.deadline
        && Database::setting("updates.stagedCommit").toString() != m_info.commit)
        download(false);
}

void UpdateManager::updateNow() { if (hasUpdate()) download(true); }

void UpdateManager::later() { /* the hourly tick stages it after the deadline */ }

void UpdateManager::download(bool installImmediately) {
    if (m_downloading || !m_info.installerUrl.isValid()) return;
    m_downloading = true;
    QNetworkRequest req(m_info.installerUrl);
    req.setHeader(QNetworkRequest::UserAgentHeader, "Atlas-Updater");
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* r = m_net->get(req);
    connect(r, &QNetworkReply::downloadProgress, this, &UpdateManager::downloadProgress);
    connect(r, &QNetworkReply::finished, this, [this, r, installImmediately] {
        r->deleteLater();
        m_downloading = false;
        if (r->error() != QNetworkReply::NoError) { emit failed(r->errorString()); return; }
        const QByteArray bytes = r->readAll();
        if (bytes.size() < 1024 * 1024 || !bytes.startsWith("MZ")) { emit failed(tr("The downloaded installer is damaged.")); return; }
        const QString sum = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
        if (!m_info.sha256.isEmpty() && sum != m_info.sha256) { emit failed(tr("The installer's checksum doesn't match the release.")); return; }
        const QString path = QDir(Paths::stagingDir()).filePath(QString::fromLatin1(kAsset));
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) { emit failed(tr("Couldn't save the installer.")); return; }
        Database::setSetting("updates.staged", path);
        Database::setSetting("updates.stagedCommit", m_info.commit);
        Database::setSetting("updates.stagedSha256", sum);
        if (installImmediately) emit readyToInstall(); else emit staged();
    });
}

bool UpdateManager::applyStagedUpdate() {
    const QString path = Database::setting("updates.staged").toString();
    if (path.isEmpty()) return false;
    const QString commit = Database::setting("updates.stagedCommit").toString();
    const QString expected = Database::setting("updates.stagedSha256").toString();
    Database::exec("DELETE FROM settings WHERE key IN ('updates.staged','updates.stagedCommit','updates.stagedSha256')");
    if (!buildCommit().isEmpty() && commit.startsWith(buildCommit())) { QFile::remove(path); return false; }   // already on it
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QString sum = QString::fromLatin1(QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex());
    f.close();
    if (sum != expected) { QFile::remove(path); return false; }          // changed since it was staged: don't run it
    // Silent install over the current one; /RELAUNCH reopens Atlas when it finishes.
    return QProcess::startDetached(path, {"/VERYSILENT", "/SUPPRESSMSGBOXES", "/NORESTART", "/CLOSEAPPLICATIONS", "/RELAUNCH"});
}

} // namespace sb
