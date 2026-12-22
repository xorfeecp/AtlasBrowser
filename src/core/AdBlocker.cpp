#include "core/AdBlocker.h"
#include "core/Engine.h"
#include "storage/Database.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QDateTime>
#include <QTextStream>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QMetaObject>
#include <QCoreApplication>
#include <QRegularExpression>
#include <string_view>
#include <thread>

namespace sb {

static const QStringList kDefaultLists = {
    "https://easylist.to/easylist/easylist.txt",
    "https://easylist.to/easylist/easyprivacy.txt",
    "https://pgl.yoyo.org/adservers/serverlist.php?hostformat=hosts&showintro=0&mimetype=plaintext",
};

AdBlocker* AdBlocker::instance() {
    static AdBlocker* a = new AdBlocker;
    return a;
}

QString AdBlocker::filterDir() const {
    QDir d(Engine::dataRoot() + "/filters");
    d.mkpath(".");
    return d.absolutePath();
}

void AdBlocker::setEnabled(bool on) {
    m_enabled = on;
    Database::setSetting("adblock.enabled", on);
}

void AdBlocker::setSiteAllowed(const QString& host, bool allowed) {
    if (allowed) m_allowedSites.insert(host); else m_allowedSites.remove(host);
    Database::setSetting("adblock.allowedSites", QStringList(m_allowedSites.begin(), m_allowedSites.end()).join('\n'));
}

void AdBlocker::setListUrls(const QStringList& urls) {
    m_listUrls = urls;
    Database::setSetting("adblock.lists", urls.join('\n'));
}

int AdBlocker::ruleCount() const {
    auto r = m_rules;
    return r ? int(r->block.size()) : 0;
}

void AdBlocker::install(std::shared_ptr<Rules> r) {
    // Called on the UI thread only (worker threads hand results back via invokeMethod),
    // and lookups also happen on the UI thread, so no locking is needed.
    m_rules = std::move(r);
    emit listsUpdated(ruleCount());
}

void AdBlocker::start() {
    m_enabled = Database::setting("adblock.enabled", true).toBool();
    const QString allowed = Database::setting("adblock.allowedSites").toString();
    for (const auto& h : allowed.split('\n', Qt::SkipEmptyParts)) m_allowedSites.insert(h);
    const QString lists = Database::setting("adblock.lists").toString();
    m_listUrls = lists.isEmpty() ? kDefaultLists : lists.split('\n', Qt::SkipEmptyParts);

    const QString compiled = filterDir() + "/compiled.txt";
    QPointer<AdBlocker> self(this);
    std::thread([self, compiled] {
        auto rules = loadCompiled(compiled);
        QMetaObject::invokeMethod(qApp, [self, rules] { if (self && rules) self->install(rules); });
    }).detach();

    // Refresh weekly (or immediately if we've never downloaded).
    const QFileInfo fi(compiled);
    if (!fi.exists() || fi.lastModified().daysTo(QDateTime::currentDateTime()) >= 7) updateLists(false);
}

void AdBlocker::updateLists(bool /*force*/) {
    if (!m_net) m_net = new QNetworkAccessManager(this);
    auto pending = std::make_shared<int>(int(m_listUrls.size()));
    auto files = std::make_shared<QStringList>();
    const QString dir = filterDir();
    for (int i = 0; i < m_listUrls.size(); ++i) {
        const QString path = QString("%1/list%2.txt").arg(dir).arg(i);
        QNetworkRequest req{QUrl(m_listUrls[i])};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        auto* reply = m_net->get(req);
        connect(reply, &QNetworkReply::finished, this, [this, reply, path, pending, files, dir] {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError) {
                QFile f(path);
                if (f.open(QIODevice::WriteOnly)) f.write(reply->readAll());
            }
            if (QFile::exists(path)) files->push_back(path);
            if (--*pending > 0) return;
            const QStringList all = *files;
            const QString out = dir + "/compiled.txt";
            QPointer<AdBlocker> self(this);
            std::thread([self, all, out] {
                auto rules = compile(all, out);
                QMetaObject::invokeMethod(qApp, [self, rules] { if (self) self->install(rules); });
            }).detach();
        });
    }
}

// Parse a single line of a hosts file / domain list / ABP list into a host.
static bool parseLine(QString line, std::string& host, bool& exception) {
    line = line.trimmed();
    exception = false;
    if (line.isEmpty() || line.startsWith('!') || line.startsWith('#') || line.startsWith('[')) return false;
    if (line.contains("##") || line.contains("#@#") || line.contains("#?#")) return false; // cosmetic

    if (line.startsWith("@@")) { exception = true; line = line.mid(2); }
    if (line.startsWith("||")) {
        // ||example.com^  or  ||example.com^$third-party
        int end = line.indexOf('^');
        if (end < 0) return false;
        QString rest = line.mid(end + 1);
        if (!rest.isEmpty() && !rest.startsWith('$')) return false;      // has a path part
        if (rest.contains("domain=") || rest.contains("~") || rest.contains("redirect")) return false;
        QString d = line.mid(2, end - 2).toLower();
        if (d.contains('/') || d.contains('*') || !d.contains('.')) return false;
        host = d.toStdString();
        return true;
    }
    if (exception) return false;
    // hosts file: "0.0.0.0 domain" / "127.0.0.1 domain"
    const QStringList parts = line.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    QString d;
    if (parts.size() >= 2 && (parts[0] == "0.0.0.0" || parts[0] == "127.0.0.1")) d = parts[1];
    else if (parts.size() == 1 && !line.contains('/') && !line.contains('$') && !line.contains('*')) d = parts[0];
    d = d.toLower();
    if (d.isEmpty() || d == "localhost" || !d.contains('.') || d.startsWith('.')) return false;
    host = d.toStdString();
    return true;
}

std::shared_ptr<AdBlocker::Rules> AdBlocker::compile(const QStringList& files, const QString& outPath) {
    auto r = std::make_shared<Rules>();
    for (const auto& path : files) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) continue;
        QTextStream ts(&f);
        std::string host;
        bool exc = false;
        while (!ts.atEnd()) {
            if (parseLine(ts.readLine(), host, exc)) (exc ? r->allow : r->block).insert(host);
        }
    }
    QFile out(outPath);
    if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
        for (const auto& h : r->block) { out.write(h.data(), qint64(h.size())); out.write("\n"); }
        for (const auto& h : r->allow) { out.write("@", 1); out.write(h.data(), qint64(h.size())); out.write("\n"); }
    }
    return r;
}

std::shared_ptr<AdBlocker::Rules> AdBlocker::loadCompiled(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return nullptr;
    auto r = std::make_shared<Rules>();
    const QByteArray all = f.readAll();
    r->block.reserve(size_t(all.count('\n')) + 16);
    qsizetype start = 0;
    while (start < all.size()) {
        qsizetype nl = all.indexOf('\n', start);
        if (nl < 0) nl = all.size();
        if (nl > start) {
            if (all[start] == '@') r->allow.emplace(all.constData() + start + 1, size_t(nl - start - 1));
            else r->block.emplace(all.constData() + start, size_t(nl - start));
        }
        start = nl + 1;
    }
    return r;
}

static bool sameSite(const QString& a, const QString& b) {
    if (a.isEmpty() || b.isEmpty()) return false;
    if (a == b || a.endsWith('.' + b) || b.endsWith('.' + a)) return true;
    // compare last two labels (cheap eTLD+1 approximation)
    auto tail = [](const QString& h) {
        const int last = h.lastIndexOf('.');
        const int prev = last > 0 ? h.lastIndexOf('.', last - 1) : -1;
        return h.mid(prev + 1);
    };
    const QString ta = tail(a);
    return ta.size() > 6 && ta == tail(b); // avoid treating "co.uk" as one site
}

// Known ad / tracker hosts blocked even before the filter lists have downloaded (first run, offline). Only ad and
// analytics endpoints: bare google.com / facebook.com stay reachable, since blocking them as third parties would break
// "Sign in with Google", reCAPTCHA, YouTube embeds and Facebook logins on other sites.
static const QStringList& coreList() {
    static const QStringList hosts{
        "doubleclick.net", "googlesyndication.com", "googleadservices.com", "google-analytics.com",
        "googletagmanager.com", "googletagservices.com", "adservice.google.com", "pagead2.googlesyndication.com",
        "connect.facebook.net", "pixel.facebook.com", "an.facebook.com", "amazon-adsystem.com", "taboola.com",
        "outbrain.com", "adnxs.com", "criteo.com", "criteo.net", "scorecardresearch.com", "quantserve.com",
        "hotjar.com", "moatads.com", "adsrvr.org", "rubiconproject.com", "pubmatic.com", "openx.net"};
    return hosts;
}

QStringList AdBlocker::coreHosts() { return coreList(); }

bool AdBlocker::thorough() { return Database::setting("adblock.thorough", false).toBool(); }

static bool builtinTracker(const QString& host) {
    const QStringList& hosts = coreList();
    for (const auto& h : hosts)
        if (host == h || host.endsWith('.' + h)) return true;
    return false;
}

bool AdBlocker::shouldBlock(const QString& requestHost, const QString& pageHost) const {
    if (!m_enabled || requestHost.isEmpty()) return false;
    if (m_allowedSites.contains(pageHost)) return false;
    if (sameSite(requestHost, pageHost)) return false;
    if (builtinTracker(requestHost)) return true;
    const auto& rules = m_rules;
    if (!rules || rules->block.empty()) return false;

    std::string h = requestHost.toStdString();
    // walk suffixes: a.b.example.com -> b.example.com -> example.com
    size_t pos = 0;
    while (true) {
        std::string_view sv(h.data() + pos, h.size() - pos);
        std::string key(sv);
        if (rules->allow.count(key)) return false;
        if (rules->block.count(key)) return true;
        const size_t dot = h.find('.', pos);
        if (dot == std::string::npos) break;
        pos = dot + 1;
        if (h.find('.', pos) == std::string::npos) break; // stop at TLD
    }
    return false;
}

} // namespace sb
