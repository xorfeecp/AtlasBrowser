#include "features/CrxInstaller.h"
#include "core/Engine.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtEndian>

namespace sb {

CrxInstaller* CrxInstaller::instance() {
    static CrxInstaller* c = new CrxInstaller;
    return c;
}

QString CrxInstaller::extensionsRoot() {
    QDir d(Engine::dataRoot() + "/Extensions");
    d.mkpath(".");
    return d.absolutePath();
}

QString CrxInstaller::idFromStoreText(const QString& text) {
    static const QRegularExpression re(QStringLiteral("(?:^|[/=?&])([a-p]{32})(?:$|[/?&#])"));
    const QString t = text.trimmed();
    static const QRegularExpression bare(QStringLiteral("^[a-p]{32}$"));
    if (bare.match(t).hasMatch()) return t;
    const auto m = re.match(t);
    return m.hasMatch() ? m.captured(1) : QString();
}

bool CrxInstaller::isStoreDetailUrl(const QUrl& url) {
    const QString h = url.host().toLower();
    return (h == "chromewebstore.google.com" || h == "chrome.google.com") && !idFromStoreText(url.toString()).isEmpty();
}

bool CrxInstaller::stripHeader(const QByteArray& crx, QByteArray* zip, QString* error) {
    if (crx.startsWith("PK\x03\x04")) { *zip = crx; return true; }   // already a plain ZIP
    if (crx.size() < 16 || !crx.startsWith("Cr24")) { *error = tr("Not a Chrome extension (.crx) file"); return false; }
    const auto u32 = [&](int at) { return qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(crx.constData() + at)); };
    const quint32 version = u32(4);
    qint64 start = 0;
    if (version == 3) start = 12 + qint64(u32(8));                       // magic, version, header size, header
    else if (version == 2) start = 16 + qint64(u32(8)) + qint64(u32(12)); // magic, version, key len, sig len, key, sig
    else { *error = tr("Unsupported CRX version %1").arg(version); return false; }
    if (start <= 0 || start >= crx.size() || !crx.mid(start, 4).startsWith("PK")) {
        *error = tr("The .crx file is damaged");
        return false;
    }
    *zip = crx.mid(start);
    return true;
}

bool CrxInstaller::extractZip(const QString& zipPath, const QString& dir, QString* error) {
    QDir().mkpath(dir);
    // tar.exe (bsdtar) ships with Windows 10 1803+ and reads ZIP archives.
    const QString sysTar = QDir(qEnvironmentVariable("SystemRoot", "C:/Windows")).filePath("System32/tar.exe");
    QProcess tar;
    tar.start(QFile::exists(sysTar) ? sysTar : QStringLiteral("tar"),
              {"-xf", QDir::toNativeSeparators(zipPath), "-C", QDir::toNativeSeparators(dir)});
    if (tar.waitForFinished(60000) && tar.exitStatus() == QProcess::NormalExit && tar.exitCode() == 0) return true;
    // Fallback: PowerShell Expand-Archive.
    QProcess ps;
    const QString cmd = QString("Expand-Archive -LiteralPath '%1' -DestinationPath '%2' -Force")
                            .arg(QDir::toNativeSeparators(zipPath).replace("'", "''"), QDir::toNativeSeparators(dir).replace("'", "''"));
    ps.start("powershell.exe", {"-NoProfile", "-NonInteractive", "-Command", cmd});
    if (ps.waitForFinished(120000) && ps.exitCode() == 0) return true;
    *error = tr("Couldn't extract the extension archive");
    return false;
}

void CrxInstaller::unpackFile(const QString& crxPath, const QString& idHint, Done done) {
    QFile f(crxPath);
    if (!f.open(QIODevice::ReadOnly)) { done(false, tr("Can't read %1").arg(QFileInfo(crxPath).fileName())); return; }
    const QByteArray crx = f.readAll();
    f.close();
    QByteArray zip;
    QString err;
    if (!stripHeader(crx, &zip, &err)) { done(false, err); return; }

    QString id = idHint;
    if (id.isEmpty()) {
        id = idFromStoreText(QFileInfo(crxPath).completeBaseName());
        if (id.isEmpty())
            id = QString::fromLatin1(QCryptographicHash::hash(crx, QCryptographicHash::Sha256).toHex().left(32));
    }
    QTemporaryDir tmp;
    if (!tmp.isValid()) { done(false, tr("No temporary folder available")); return; }
    const QString zipPath = tmp.filePath("ext.zip");
    QFile z(zipPath);
    if (!z.open(QIODevice::WriteOnly) || z.write(zip) != zip.size()) { done(false, tr("Couldn't write the archive")); return; }
    z.close();

    const QString target = QDir(extensionsRoot()).filePath(id);
    QDir(target).removeRecursively();            // a reinstall replaces the old version
    if (!extractZip(zipPath, target, &err)) { done(false, err); return; }

    // Some archives wrap everything in one top-level folder.
    QString root = target;
    if (!QFile::exists(QDir(root).filePath("manifest.json"))) {
        const auto subs = QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        if (subs.size() == 1 && QFile::exists(QDir(root).filePath(subs.first() + "/manifest.json")))
            root = QDir(root).filePath(subs.first());
    }
    if (!QFile::exists(QDir(root).filePath("manifest.json"))) { done(false, tr("The extension has no manifest.json")); return; }
    QDir(QDir(root).filePath("_metadata")).removeRecursively();   // WebView2 rejects names starting with '_'
    done(true, QDir::toNativeSeparators(root));
}

void CrxInstaller::installFromStore(const QString& idOrUrl, const QString& browserVersion, Done done) {
    const QString id = idFromStoreText(idOrUrl);
    if (id.isEmpty()) { done(false, tr("That isn't a Chrome Web Store link or extension id")); return; }
    if (!m_net) m_net = new QNetworkAccessManager(this);
    // The update service answers with a redirect to the signed CRX3 file.
    QUrl url("https://clients2.google.com/service/update2/crx");
    QUrlQuery q;
    q.addQueryItem("response", "redirect");
    q.addQueryItem("prodversion", browserVersion.isEmpty() ? QStringLiteral("130.0") : browserVersion.section(' ', 0, 0));
    q.addQueryItem("acceptformat", "crx2,crx3");
    q.addQueryItem("x", QString("id=%1&uc").arg(id));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                                                   "(KHTML, like Gecko) Chrome/130.0 Safari/537.36");
    QNetworkReply* reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, done] {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || body.size() < 16) {
            done(false, reply->error() != QNetworkReply::NoError ? reply->errorString() : tr("The store returned no file"));
            return;
        }
        QTemporaryDir tmp;
        const QString path = tmp.filePath(id + ".crx");
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) { done(false, tr("Couldn't save the download")); return; }
        f.write(body);
        f.close();
        unpackFile(path, id, done);
    });
}

} // namespace sb
