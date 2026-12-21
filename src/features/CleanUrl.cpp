#include "features/CleanUrl.h"
#include <QUrlQuery>

namespace sb {

static bool isTracker(const QString& rawKey, bool forCopy) {
    const QString k = rawKey.toLower();
    if (k.startsWith("utm_")) return true;
    static const char* const always[] = {"fbclid", "gclid", "dclid", "gbraid", "wbraid", "msclkid", "mc_eid", "mc_cid",
                                         "igshid", "_hsenc", "_hsmi", "yclid", "twclid", "ttclid"};
    for (const char* t : always) if (k == QLatin1String(t)) return true;
    if (forCopy && (k == "si" || k == "ref_src" || k == "ref_url" || k == "feature")) return true;
    return false;
}

bool hasTrackers(const QUrl& url, bool forCopy) {
    if (!url.hasQuery() || !url.scheme().startsWith("http")) return false;
    const auto items = QUrlQuery(url).queryItems(QUrl::FullyEncoded);
    for (const auto& kv : items) if (isTracker(kv.first, forCopy)) return true;
    return false;
}

QUrl stripTrackers(const QUrl& url, bool forCopy) {
    if (!hasTrackers(url, forCopy)) return url;
    QUrlQuery in(url), out;
    for (const auto& kv : in.queryItems(QUrl::FullyEncoded))
        if (!isTracker(kv.first, forCopy)) out.addQueryItem(kv.first, kv.second);
    QUrl clean = url;
    if (out.isEmpty()) clean.setQuery(QString());
    else clean.setQuery(out.query(QUrl::FullyEncoded), QUrl::StrictMode);
    return clean;
}

} // namespace sb
