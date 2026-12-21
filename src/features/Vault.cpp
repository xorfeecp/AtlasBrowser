#include "features/Vault.h"
#include "storage/Database.h"
#include <QDateTime>
#include <QFile>
#include <QStringList>
#include <QUrl>
#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#endif

namespace sb {

static QByteArray protect(const QByteArray& plain) {
#ifdef _WIN32
    DATA_BLOB in{DWORD(plain.size()), reinterpret_cast<BYTE*>(const_cast<char*>(plain.constData()))}, out{};
    if (!CryptProtectData(&in, L"SearchBrowser", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    QByteArray r(reinterpret_cast<const char*>(out.pbData), int(out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return r;
#else
    Q_UNUSED(plain);
    return {};
#endif
}

static QByteArray unprotect(const QByteArray& blob) {
#ifdef _WIN32
    DATA_BLOB in{DWORD(blob.size()), reinterpret_cast<BYTE*>(const_cast<char*>(blob.constData()))}, out{};
    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) return {};
    QByteArray r(reinterpret_cast<const char*>(out.pbData), int(out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return r;
#else
    Q_UNUSED(blob);
    return {};
#endif
}

void Vault::ensureTable() {
    static bool done = false;
    if (done) return;
    done = true;
    Database::exec("CREATE TABLE IF NOT EXISTS vault(id INTEGER PRIMARY KEY AUTOINCREMENT, profile_id TEXT NOT NULL,"
                   " origin TEXT NOT NULL, username TEXT, secret BLOB NOT NULL, created INTEGER,"
                   " UNIQUE(profile_id, origin, username))");
}

QString Vault::originKey(const QString& s) {
    QString h = s.contains("://") ? QUrl(s).host() : s;
    h = h.trimmed().toLower();
    if (h.startsWith("www.")) h = h.mid(4);
    return h;
}

bool Vault::save(const QString& profileId, const QString& origin, const QString& username, const QString& password) {
    ensureTable();
    const QString o = originKey(origin);
    if (o.isEmpty() || password.isEmpty()) return false;
    const QByteArray blob = protect(password.toUtf8());
    if (blob.isEmpty()) return false;
    Database::exec("INSERT INTO vault(profile_id,origin,username,secret,created) VALUES(?,?,?,?,?)"
                   " ON CONFLICT(profile_id,origin,username) DO UPDATE SET secret=excluded.secret",
                   {profileId, o, username, blob, QDateTime::currentSecsSinceEpoch()});
    return true;
}

QList<Vault::Entry> Vault::find(const QString& profileId, const QString& host) {
    ensureTable();
    QList<Entry> out;
    const QString h = originKey(host);
    if (h.isEmpty()) return out;
    auto q = Database::exec("SELECT id,origin,username FROM vault WHERE profile_id=? ORDER BY created DESC", {profileId});
    while (q.next()) {
        const QString o = q.value(1).toString();
        if (h == o || h.endsWith("." + o)) out.push_back({q.value(0).toLongLong(), o, q.value(2).toString()});
    }
    return out;
}

QList<Vault::Entry> Vault::all(const QString& profileId) {
    ensureTable();
    QList<Entry> out;
    auto q = Database::exec("SELECT id,origin,username FROM vault WHERE profile_id=? ORDER BY origin", {profileId});
    while (q.next()) out.push_back({q.value(0).toLongLong(), q.value(1).toString(), q.value(2).toString()});
    return out;
}

QString Vault::password(qint64 id) {
    ensureTable();
    const QByteArray blob = Database::scalar("SELECT secret FROM vault WHERE id=?", {id}).toByteArray();
    return QString::fromUtf8(unprotect(blob));
}

bool Vault::has(const QString& profileId, const QString& origin, const QString& username, const QString& pw) {
    ensureTable();
    const QVariant id = Database::scalar("SELECT id FROM vault WHERE profile_id=? AND origin=? AND username=?",
                                         {profileId, originKey(origin), username});
    return id.isValid() && !id.isNull() && password(id.toLongLong()) == pw;
}

int Vault::count(const QString& profileId) {
    ensureTable();
    return profileId.isEmpty() ? Database::scalar("SELECT COUNT(*) FROM vault", {}, 0).toInt()
                               : Database::scalar("SELECT COUNT(*) FROM vault WHERE profile_id=?", {profileId}, 0).toInt();
}

void Vault::remove(qint64 id) { ensureTable(); Database::exec("DELETE FROM vault WHERE id=?", {id}); }
void Vault::clear(const QString& profileId) { ensureTable(); Database::exec("DELETE FROM vault WHERE profile_id=?", {profileId}); }

bool Vault::isNever(const QString& profileId, const QString& origin) {
    return Database::setting("vault.never." + profileId).toString().split(',', Qt::SkipEmptyParts).contains(originKey(origin));
}

void Vault::setNever(const QString& profileId, const QString& origin) {
    QStringList l = Database::setting("vault.never." + profileId).toString().split(',', Qt::SkipEmptyParts);
    if (!l.contains(originKey(origin))) l << originKey(origin);
    Database::setSetting("vault.never." + profileId, l.join(','));
}

// Minimal RFC 4180 reader (quoted fields, doubled quotes, embedded newlines).
static QList<QStringList> parseCsv(const QString& text) {
    QList<QStringList> rows;
    QStringList row;
    QString field;
    bool quoted = false;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (quoted) {
            if (c == '"') {
                if (i + 1 < text.size() && text[i + 1] == '"') { field += '"'; ++i; }
                else quoted = false;
            } else field += c;
            continue;
        }
        if (c == '"') quoted = true;
        else if (c == ',') { row << field; field.clear(); }
        else if (c == '\n' || c == '\r') {
            if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
            row << field; field.clear();
            if (!(row.size() == 1 && row[0].isEmpty())) rows << row;
            row.clear();
        } else field += c;
    }
    if (!field.isEmpty() || !row.isEmpty()) { row << field; rows << row; }
    return rows;
}

int Vault::importCsv(const QString& path, const QString& profileId, QString* error) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { if (error) *error = QObject::tr("Can't open %1").arg(path); return 0; }
    const auto rows = parseCsv(QString::fromUtf8(f.readAll()));
    if (rows.size() < 2) { if (error) *error = QObject::tr("The file has no saved passwords."); return 0; }
    int cu = -1, cn = -1, cp = -1;
    const QStringList head = rows[0];
    for (int i = 0; i < head.size(); ++i) {
        const QString h = head[i].trimmed().toLower();
        if (cu < 0 && (h == "url" || h == "origin" || h == "login_uri" || h == "website" || h == "hostname")) cu = i;
        else if (cn < 0 && (h == "username" || h == "login_username" || h == "user" || h == "login" || h == "email")) cn = i;
        else if (cp < 0 && (h == "password" || h == "login_password")) cp = i;
    }
    if (cu < 0 || cp < 0) { if (error) *error = QObject::tr("Unrecognised CSV: it needs url and password columns."); return 0; }
    int n = 0;
    Database::transaction();
    for (int r = 1; r < rows.size(); ++r) {
        const QStringList& row = rows[r];
        if (row.size() <= std::max(cu, cp)) continue;
        if (save(profileId, row[cu], cn >= 0 && cn < row.size() ? row[cn] : QString(), row[cp])) ++n;
    }
    Database::commit();
    return n;
}

int Vault::importLogins(const QList<FirefoxImporter::Login>& logins, const QString& profileId) {
    int n = 0;
    Database::transaction();
    for (const auto& l : logins) if (save(profileId, l.origin, l.username, l.password)) ++n;
    Database::commit();
    return n;
}

} // namespace sb
