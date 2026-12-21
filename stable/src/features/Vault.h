#pragma once
#include "features/FirefoxImporter.h"
#include <QList>
#include <QString>

namespace sb {

// Per-profile password vault. Secrets are encrypted with Windows DPAPI (CryptProtectData, bound to the signed-in
// Windows user) and stored in the browser database; nothing is ever written in plain text.
class Vault {
public:
    struct Entry { qint64 id = 0; QString origin, username; };

    static bool save(const QString& profileId, const QString& origin, const QString& username, const QString& password);
    static QList<Entry> find(const QString& profileId, const QString& host);    // exact host or a parent domain
    static QList<Entry> all(const QString& profileId);
    static QString password(qint64 id);
    static bool has(const QString& profileId, const QString& origin, const QString& username, const QString& password);
    static int count(const QString& profileId = {});
    static void remove(qint64 id);
    static void clear(const QString& profileId);

    // "Never save for this site"
    static bool isNever(const QString& profileId, const QString& origin);
    static void setNever(const QString& profileId, const QString& origin);

    // Chrome / Edge / Firefox / Bitwarden-style CSV export (url, username, password columns).
    static int importCsv(const QString& path, const QString& profileId, QString* error = nullptr);
    static int importLogins(const QList<FirefoxImporter::Login>& logins, const QString& profileId);

    static QString originKey(const QString& urlOrHost);   // "github.com" (scheme, www. and path stripped)

private:
    static void ensureTable();
};

} // namespace sb
