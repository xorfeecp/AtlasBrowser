#include "features/Search.h"
#include "storage/Database.h"
#include "model/Workspace.h"
#include <QSet>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QDateTime>
#include <QRegularExpression>
#include <QHostAddress>

namespace sb {

Search* Search::instance() {
    static Search* s = new Search;
    return s;
}

void Search::load() {
    m_engines.clear();
    auto q = Database::exec("SELECT id,name,keyword,url_template,suggest_template,is_default FROM search_engines ORDER BY position");
    while (q.next())
        m_engines.push_back({q.value(0).toString(), q.value(1).toString(), q.value(2).toString(),
                             q.value(3).toString(), q.value(4).toString(), q.value(5).toBool()});
    // v2: only Google (default) and YouTube. Older installs seeded eight engines; replace them once.
    if (!m_engines.isEmpty() && Database::setting("engines.v2", false).toBool()) return;
    Database::setSetting("engines.v2", true);

    // %s is replaced by the URL-encoded query.
    const QList<SearchEngine> defaults = {
        {"", "Google", "g", "https://www.google.com/search?q=%s",
         "https://suggestqueries.google.com/complete/search?client=firefox&q=%s", true},
        {"", "YouTube", "yt", "https://www.youtube.com/results?search_query=%s",
         "https://suggestqueries.google.com/complete/search?client=firefox&ds=yt&q=%s", false},
    };
    setEngines(defaults);
}

void Search::setEngines(const QList<SearchEngine>& engines) {
    Database::transaction();
    Database::exec("DELETE FROM search_engines");
    m_engines.clear();
    int pos = 0;
    bool haveDefault = false;
    for (SearchEngine e : engines) {
        if (e.id.isEmpty()) e.id = Database::newId();
        if (e.isDefault && haveDefault) e.isDefault = false;
        haveDefault |= e.isDefault;
        Database::exec("INSERT INTO search_engines(id,name,keyword,url_template,suggest_template,is_default,position)"
                       " VALUES(?,?,?,?,?,?,?)",
                       {e.id, e.name, e.keyword.isEmpty() ? QVariant() : QVariant(e.keyword), e.urlTemplate,
                        e.suggestTemplate, int(e.isDefault), pos++});
        m_engines.push_back(e);
    }
    Database::commit();
    if (!haveDefault && !m_engines.isEmpty()) m_engines.first().isDefault = true;
}

SearchEngine Search::defaultEngine() const {
    for (const auto& e : m_engines) if (e.isDefault) return e;
    return m_engines.isEmpty() ? SearchEngine{} : m_engines.first();
}

static QUrl fill(const QString& tpl, const QString& query) {
    QString enc = QString::fromUtf8(QUrl::toPercentEncoding(query));
    QString t = tpl;
    t.replace("{query}", "%s");
    return QUrl(t.replace("%s", enc));
}

bool Search::looksLikeUrl(const QString& raw) {
    const QString t = raw.trimmed();
    if (t.isEmpty() || t.contains(' ')) return false;
    static const QRegularExpression scheme("^[a-zA-Z][a-zA-Z0-9+.-]*:");
    if (scheme.match(t).hasMatch() && !t.startsWith("localhost:")) {
        const QString s = t.section(':', 0, 0).toLower();
        return s == "http" || s == "https" || s == "file" || s == "about" || s == "edge" || s == "data"
               || s == "view-source" || s == "chrome-extension" || s == "mailto";
    }
    const QString host = t.section('/', 0, 0).section(':', 0, 0);
    if (host == "localhost") return true;
    if (!QHostAddress(host).isNull()) return true;
    static const QRegularExpression domain("^([a-zA-Z0-9-]+\\.)+[a-zA-Z]{2,}$");
    return domain.match(host).hasMatch();
}

Search::Resolved Search::resolve(const QString& input) const {
    Resolved r;
    const QString t = input.trimmed();
    if (t.startsWith('>')) {
        r.kind = Resolved::Command;
        r.command = t.mid(1).trimmed();
        return r;
    }
    // "@yt lofi", "@gh qt webview2", "@wiki typography", "@g ..." (and "@<keyword>" for any engine keyword).
    if (t.startsWith('@') && t.size() > 1) {
        const int s2 = t.indexOf(' ');
        const QString kw = (s2 > 0 ? t.mid(1, s2 - 1) : t.mid(1)).toLower();
        const QString q = s2 > 0 ? t.mid(s2 + 1).trimmed() : QString();
        struct Site { const char* kw; const char* name; const char* home; const char* search; };
        static const Site sites[] = {
            {"yt", "YouTube", "https://www.youtube.com", "https://www.youtube.com/results?search_query=%s"},
            {"gh", "GitHub", "https://github.com", "https://github.com/search?q=%s"},
            {"wiki", "Wikipedia", "https://en.wikipedia.org", "https://en.wikipedia.org/w/index.php?search=%s"},
            {"g", "Google", "https://www.google.com", "https://www.google.com/search?q=%s"},
        };
        for (const Site& st : sites) if (kw == QLatin1String(st.kw)) {
            r.url = q.isEmpty() ? QUrl(st.home) : fill(st.search, q);
            r.engineName = st.name;
            return r;
        }
        for (const auto& e : m_engines) if (!e.keyword.isEmpty() && e.keyword.toLower() == kw && !q.isEmpty()) {
            r.url = fill(e.urlTemplate, q);
            r.engineName = e.name;
            return r;
        }
    }
    // Site shortcut: "<keyword> <query>"
    const int sp = t.indexOf(' ');
    if (sp > 0) {
        const QString kw = t.left(sp).toLower();
        for (const auto& e : m_engines) {
            if (!e.keyword.isEmpty() && e.keyword.toLower() == kw) {
                r.url = fill(e.urlTemplate, t.mid(sp + 1).trimmed());
                r.engineName = e.name;
                return r;
            }
        }
    }
    if (looksLikeUrl(t)) {
        r.url = QUrl::fromUserInput(t);
        return r;
    }
    const SearchEngine e = defaultEngine();
    r.url = fill(e.urlTemplate.isEmpty() ? "https://duckduckgo.com/?q=%s" : e.urlTemplate, t);
    r.engineName = e.name;
    return r;
}

void Search::requestSuggestions(const QString& text) {
    if (m_pending) { m_pending->abort(); m_pending = nullptr; }
    QString query = text.trimmed();
    SearchEngine engine = defaultEngine();
    const int sp = query.indexOf(' ');
    if (sp > 0) {
        for (const auto& e : m_engines)
            if (!e.keyword.isEmpty() && e.keyword.compare(query.left(sp), Qt::CaseInsensitive) == 0) {
                engine = e;
                query = query.mid(sp + 1);
                break;
            }
    }
    if (query.isEmpty() || query.startsWith('>') || engine.suggestTemplate.isEmpty() || looksLikeUrl(query)) {
        emit suggestionsReady(text, {});
        return;
    }
    if (!m_net) m_net = new QNetworkAccessManager(this);
    QNetworkRequest req(fill(engine.suggestTemplate, query));
    req.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 Atlas");
    auto* reply = m_net->get(req);
    m_pending = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, text] {
        reply->deleteLater();
        if (m_pending == reply) m_pending = nullptr;
        if (reply->error() != QNetworkReply::NoError) return;
        QStringList out;
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (doc.isArray()) {
            const auto arr = doc.array();
            // OpenSearch: ["query", ["s1","s2",...]]  |  DDG list: same shape
            if (arr.size() >= 2 && arr[1].isArray())
                for (const auto& v : arr[1].toArray()) out << v.toString();
            else // [{"phrase": "..."}] (old DDG)
                for (const auto& v : arr) if (v.isObject()) out << v.toObject().value("phrase").toString();
        }
        out.removeAll(QString());
        emit suggestionsReady(text, out.mid(0, 6));
    });
}

void Search::recordVisit(const QUrl& url, const QString& title) {
    const QString s = url.toString();
    if (url.scheme() != "http" && url.scheme() != "https") return;
    Database::exec("INSERT INTO history(url,title,visit_count,last_visit) VALUES(?,?,1,?)"
                   " ON CONFLICT(url) DO UPDATE SET visit_count=visit_count+1, last_visit=excluded.last_visit,"
                   " title=CASE WHEN excluded.title<>'' THEN excluded.title ELSE history.title END",
                   {s, title, QDateTime::currentSecsSinceEpoch()});
}

QList<Search::HistoryHit> Search::historyMatches(const QString& text, int limit) const {
    QList<HistoryHit> r;
    if (text.trimmed().isEmpty()) return r;
    const QString like = "%" + text.trimmed() + "%";
    auto q = Database::exec("SELECT url,title FROM history WHERE url LIKE ? OR title LIKE ?"
                            " ORDER BY visit_count*3 + (last_visit/86400) DESC LIMIT ?", {like, like, limit});
    while (q.next()) r.push_back({q.value(0).toString(), q.value(1).toString()});
    return r;
}

QList<Search::HistoryHit> Search::bookmarkMatches(const QString& text, int limit) const {
    QList<HistoryHit> r;
    const QString needle = text.trimmed();
    if (needle.isEmpty()) return r;
    // The bookmark store (pins inside bookmark roots, every Space) first; then the flat list older imports kept.
    QSet<QString> seen;
    auto* ws = Workspace::instance();
    for (const auto& sp : ws->spaces())
        for (const Pin& p : ws->bookmarks(sp.id)) {
            if (r.size() >= limit) return r;
            if (!p.title.contains(needle, Qt::CaseInsensitive) && !p.url.contains(needle, Qt::CaseInsensitive)) continue;
            const QString k = Workspace::bookmarkKey(QUrl(p.url));
            if (seen.contains(k)) continue;
            seen.insert(k);
            r.push_back({p.url, p.title});
        }
    const QString like = "%" + needle + "%";
    auto q = Database::exec("SELECT url,title FROM bookmarks WHERE url LIKE ? OR title LIKE ? LIMIT ?", {like, like, limit * 2});
    while (q.next() && r.size() < limit) {
        const QString k = Workspace::bookmarkKey(QUrl(q.value(0).toString()));
        if (seen.contains(k)) continue;
        seen.insert(k);
        r.push_back({q.value(0).toString(), q.value(1).toString()});
    }
    return r;
}

} // namespace sb
