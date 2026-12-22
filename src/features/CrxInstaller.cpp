#include "features/CrxInstaller.h"
#include "core/Engine.h"
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QIcon>
#include <QPixmap>
#include <QJsonObject>
#include <QJsonDocument>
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

// ---- CRX3 header: protobuf CrxFileHeader { 2/3: AsymmetricKeyProof{1: public_key, 2: signature}; 10000: signed_header_data
// = SignedData{1: crx_id} }. The extension id is the first 16 bytes of SHA-256(public key), hex digits mapped 0-f -> a-p.
static QString idFromKey(const QByteArray& key) {
    const QByteArray h = QCryptographicHash::hash(key, QCryptographicHash::Sha256).left(16).toHex();
    QString id;
    for (char c : h) id += QChar('a' + (c <= '9' ? c - '0' : c - 'a' + 10));
    return id;
}

namespace {
struct Pb {
    const QByteArray& b; int pos = 0, end = 0;
    bool varint(quint64* v) {
        *v = 0;
        for (int shift = 0; pos < end && shift < 64; shift += 7) {
            const quint8 c = quint8(b[pos++]);
            *v |= quint64(c & 0x7F) << shift;
            if (!(c & 0x80)) return true;
        }
        return false;
    }
    // Next length-delimited field (others skipped). Returns false at the end / on malformed data.
    bool next(quint64* field, QByteArray* bytes) {
        while (pos < end) {
            quint64 tag = 0, len = 0;
            if (!varint(&tag)) return false;
            const int wt = int(tag & 7);
            *field = tag >> 3;
            if (wt == 2) {
                if (!varint(&len) || len > quint64(end - pos)) return false;
                *bytes = b.mid(pos, int(len));
                pos += int(len);
                return true;
            }
            if (wt == 0) { if (!varint(&len)) return false; }
            else if (wt == 1) pos += 8;
            else if (wt == 5) pos += 4;
            else return false;
        }
        return false;
    }
};
} // namespace

QByteArray CrxInstaller::publicKey(const QByteArray& crx, QString* id) {
    if (crx.size() < 16 || !crx.startsWith("Cr24")) return {};
    const auto u32 = [&](int at) { return qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(crx.constData() + at)); };
    const quint32 version = u32(4);
    if (version == 2) {
        const QByteArray key = crx.mid(16, int(u32(8)));
        if (id) *id = idFromKey(key);
        return key;
    }
    if (version != 3) return {};
    const QByteArray header = crx.mid(12, int(u32(8)));
    Pb pb{header, 0, int(header.size())};
    QList<QByteArray> keys;
    QByteArray crxId, bytes;
    quint64 field = 0;
    while (pb.next(&field, &bytes)) {
        if (field == 2 || field == 3) {
            const QByteArray proof = bytes;
            Pb kp{proof, 0, int(proof.size())};
            quint64 f2 = 0; QByteArray v;
            while (kp.next(&f2, &v)) if (f2 == 1) { keys << v; break; }
        } else if (field == 10000) {
            const QByteArray sd = bytes;
            Pb sp{sd, 0, int(sd.size())};
            quint64 f2 = 0; QByteArray v;
            while (sp.next(&f2, &v)) if (f2 == 1) { crxId = v; break; }
        }
    }
    for (const QByteArray& k : keys) {
        if (!crxId.isEmpty() && QCryptographicHash::hash(k, QCryptographicHash::Sha256).left(16) != crxId) continue;
        if (id) *id = idFromKey(k);
        return k;
    }
    return {};
}

// Resolve "__MSG_appName__" style names from _locales (en, en_US, then the default_locale).
QString CrxInstaller::manifestName(const QString& dir) {
    QFile f(QDir(dir).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    QString name = m.value("name").toString();
    if (name.startsWith("__MSG_") && name.endsWith("__")) {
        const QString key = name.mid(6, name.size() - 8).toLower();
        for (const QString& loc : {QStringLiteral("en"), QStringLiteral("en_US"), m.value("default_locale").toString()}) {
            QFile lf(QDir(dir).filePath("_locales/" + loc + "/messages.json"));
            if (loc.isEmpty() || !lf.open(QIODevice::ReadOnly)) continue;
            const QJsonObject msgs = QJsonDocument::fromJson(lf.readAll()).object();
            for (auto it = msgs.begin(); it != msgs.end(); ++it)
                if (it.key().toLower() == key) return it.value().toObject().value("message").toString();
        }
    }
    return name;
}

// The action popup page ("action" in MV3, "browser_action" / "page_action" in MV2), relative to the folder.
QString CrxInstaller::manifestPopup(const QString& dir) {
    QFile f(QDir(dir).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    for (const char* k : {"action", "browser_action", "page_action"}) {
        const QString p = m.value(k).toObject().value("default_popup").toString();
        if (!p.isEmpty()) return p;
    }
    return {};
}

QString CrxInstaller::manifestSidePanel(const QString& dir) {
    QFile f(QDir(dir).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object().value("side_panel").toObject().value("default_path").toString();
}

QString CrxInstaller::manifestActionShortcut(const QString& dir) {
    QFile f(QDir(dir).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject cmds = QJsonDocument::fromJson(f.readAll()).object().value("commands").toObject();
    for (const char* k : {"_execute_action", "_execute_browser_action", "_execute_page_action"}) {
        const QJsonObject key = cmds.value(k).toObject().value("suggested_key").toObject();
        const QString s = key.value("windows").toString(key.value("default").toString());
        if (!s.isEmpty()) return s;
    }
    return {};
}

QList<QPair<QString, QString>> CrxInstaller::manifestCommands(const QString& dir) {
    QList<QPair<QString, QString>> out;
    QFile f(QDir(dir).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QJsonObject cmds = QJsonDocument::fromJson(f.readAll()).object().value("commands").toObject();
    for (auto it = cmds.begin(); it != cmds.end(); ++it) {
        if (it.key().startsWith("_execute_")) continue;
        const QJsonObject key = it.value().toObject().value("suggested_key").toObject();
        const QString k = key.value("windows").toString(key.value("default").toString());
        if (!k.isEmpty()) out.push_back({it.key(), k});
    }
    return out;
}

bool CrxInstaller::manifestHasAction(const QString& dir) {
    QFile f(QDir(dir).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    return m.contains("action") || m.contains("browser_action");
}

// Largest manifest icon as a QIcon (empty when there is none).
QIcon CrxInstaller::manifestIcon(const QString& dir) {
    QFile f(QDir(dir).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    QJsonObject icons = m.value("icons").toObject();
    if (icons.isEmpty()) {
        const QJsonValue ai = m.value("action").toObject().value("default_icon");
        if (ai.isObject()) icons = ai.toObject();
        else if (ai.isString()) icons.insert("16", ai);
    }
    int best = -1; QString path;
    for (auto it = icons.begin(); it != icons.end(); ++it)
        if (it.key().toInt() > best && it.value().isString()) { best = it.key().toInt(); path = it.value().toString(); }
    if (path.isEmpty()) return {};
    QPixmap pm(QDir(dir).filePath(path));
    return pm.isNull() ? QIcon() : QIcon(pm);
}

// Folder an extension was unpacked to, by the id WebView2 reports (folders are named after the store id, and the
// manifest "key" makes WebView2 use that same id).
QString CrxInstaller::folderForId(const QString& id) {
    const QString d = QDir(extensionsRoot()).filePath(id);
    if (QFile::exists(QDir(d).filePath("manifest.json"))) return d;
    const auto subs = QDir(d).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (subs.size() == 1 && QFile::exists(QDir(d).filePath(subs.first() + "/manifest.json"))) return QDir(d).filePath(subs.first());
    return {};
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

    QString keyId;
    const QByteArray key = publicKey(crx, &keyId);
    QString id = idHint.isEmpty() ? keyId : idHint;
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
    // Pin the store id: an unpacked extension's id is otherwise a hash of its folder path, which breaks extensions
    // that message themselves by id or use OAuth redirect URLs. Chrome does the same with the CRX public key.
    if (!key.isEmpty() && (idHint.isEmpty() || keyId == idHint)) {
        QFile mf(QDir(root).filePath("manifest.json"));
        if (mf.open(QIODevice::ReadOnly)) {
            QJsonParseError pe{};
            QJsonDocument doc = QJsonDocument::fromJson(mf.readAll(), &pe);
            mf.close();
            if (pe.error == QJsonParseError::NoError && doc.isObject() && !doc.object().contains("key")) {
                QJsonObject o = doc.object();
                o.insert("key", QString::fromLatin1(key.toBase64()));
                if (mf.open(QIODevice::WriteOnly | QIODevice::Truncate)) mf.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
            }
        }
    }
    done(true, QDir::toNativeSeparators(root));
}

void CrxInstaller::installFromStore(const QString& idOrUrl, const QString& browserVersion, Done done) {
    const QString id = idFromStoreText(idOrUrl);
    if (id.isEmpty()) { done(false, tr("That isn't a Chrome Web Store link or extension id")); return; }
    if (!m_net) m_net = new QNetworkAccessManager(this);
    // The update service answers with a redirect to the signed CRX3 file.
    QUrl url("https://clients2.google.com/service/update2/crx");
    // prodversion must look like a current Chrome or the service answers "no update" (an empty 204/HTML body).
    QString prodVersion = browserVersion.section(' ', 0, 0).section('.', 0, 0);
    if (prodVersion.toInt() < 120) prodVersion = QStringLiteral("131");
    // Exactly what Chrome sends: x=id%3D<ID>%26uc (the nested "id=<ID>&uc" must stay percent-encoded).
    // The same parameters Chrome itself sends for an on-demand install (some listings answer nothing without os/arch).
    url.setQuery(QStringLiteral("response=redirect&os=win&arch=x64&os_arch=x86_64&nacl_arch=x86-64&prod=chromecrx&prodchannel=&prodversion=")
                     + prodVersion + QStringLiteral(".0.0.0&lang=en-US&acceptformat=crx3,crx2&x=id%3D") + id
                     + QStringLiteral("%26installsource%3Dondemand%26uc"),
                 QUrl::StrictMode);
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
                                                   "(KHTML, like Gecko) Chrome/" + prodVersion + ".0.0.0 Safari/537.36");
    req.setMaximumRedirectsAllowed(10);
    req.setTransferTimeout(60000);
    QNetworkReply* reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, done] {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || body.size() < 16) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            done(false, reply->error() != QNetworkReply::NoError
                            ? reply->errorString()
                            : tr("The Chrome Web Store sent no file for this extension (HTTP %1). It may not be offered "
                                 "to this browser version or region.").arg(status));
            return;
        }
        if (!body.startsWith("Cr24") && !body.startsWith("PK")) {
            done(false, tr("The Chrome Web Store didn't return the extension (it may be unavailable in your region)"));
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
