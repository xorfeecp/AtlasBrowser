#include "features/SiteStore.h"
#include "storage/Database.h"
#include "core/Engine.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSaveFile>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace sb {

SiteStore* SiteStore::instance() {
    static SiteStore* s = new SiteStore;
    return s;
}

QString SiteStore::hostKey(const QUrl& url) {
    QString h = url.host().toLower();
    if (h.startsWith("www.")) h = h.mid(4);
    return h;
}

void SiteStore::load() {
    m_css.clear(); m_hide.clear(); m_zoom.clear(); m_boosts.clear();
    auto q = Database::exec("SELECT host, css FROM site_css");
    while (q.next()) m_css.insert(q.value(0).toString(), q.value(1).toString());
    q = Database::exec("SELECT host, selector FROM hide_rules ORDER BY id");
    while (q.next()) m_hide[q.value(0).toString()].push_back(q.value(1).toString());
    q = Database::exec("SELECT key, value FROM settings WHERE key LIKE 'boost.flags.%'");
    while (q.next()) m_boosts.insert(q.value(0).toString().mid(12), q.value(1).toInt());
    q = Database::exec("SELECT host, zoom FROM site_zoom");
    while (q.next()) m_zoom.insert(q.value(0).toString(), q.value(1).toDouble());
    // %LOCALAPPDATA%/Atlas/Boosts/<domain>.css: one plain CSS file per site, editable outside Atlas. A file wins over
    // the database copy; database-only CSS from older builds is written out once.
    const QDir dir(boostsDir());
    for (const QFileInfo& fi : dir.entryInfoList({"*.css"}, QDir::Files)) {
        QFile f(fi.absoluteFilePath());
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QString css = QString::fromUtf8(f.readAll());
        if (!css.trimmed().isEmpty()) m_css.insert(fi.completeBaseName().toLower(), css);
    }
    for (auto it = m_css.cbegin(); it != m_css.cend(); ++it)
        if (!QFileInfo::exists(dir.filePath(it.key() + ".css"))) writeCssFile(it.key(), it.value());
    bump();
}

QString SiteStore::boostsDir() {
    QDir d(Engine::dataRoot() + "/Boosts");
    d.mkpath(".");
    return d.absolutePath();
}

void SiteStore::writeCssFile(const QString& host, const QString& css) {
    static const QRegularExpression safe(QStringLiteral("^[a-z0-9.\\-]+$"));
    if (!safe.match(host).hasMatch()) return;                    // a host name only, never a path
    const QString path = QDir(boostsDir()).filePath(host + ".css");
    if (css.trimmed().isEmpty()) { QFile::remove(path); return; }
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(css.toUtf8());
    f.commit();
}

void SiteStore::setBoosts(const QString& host, int flags) {
    if (host.isEmpty() || m_boosts.value(host, 0) == flags) return;
    if (flags == 0) { m_boosts.remove(host); Database::exec("DELETE FROM settings WHERE key=?", {"boost.flags." + host}); }
    else { m_boosts.insert(host, flags); Database::setSetting("boost.flags." + host, flags); }
    bump();
}

void SiteStore::resetSite(const QString& host) {
    setCss(host, QString());
    clearHideRules(host);
    setBoosts(host, 0);
}

void SiteStore::bump() {
    ++m_revision;
    emit stylesChanged();
}

void SiteStore::setCss(const QString& host, const QString& css) {
    if (css.trimmed().isEmpty()) {
        m_css.remove(host);
        Database::exec("DELETE FROM site_css WHERE host=?", {host});
    } else {
        m_css.insert(host, css);
        Database::exec("INSERT INTO site_css(host,css) VALUES(?,?) ON CONFLICT(host) DO UPDATE SET css=excluded.css",
                       {host, css});
    }
    writeCssFile(host, css);
    bump();
}

void SiteStore::addHideRule(const QString& host, const QString& selector) {
    if (selector.isEmpty() || m_hide.value(host).contains(selector)) return;
    m_hide[host].push_back(selector);
    Database::exec("INSERT INTO hide_rules(host,selector,created) VALUES(?,?,?)",
                   {host, selector, QDateTime::currentSecsSinceEpoch()});
    bump();
}

bool SiteStore::undoLastHideRule(const QString& host) {
    auto it = m_hide.find(host);
    if (it == m_hide.end() || it->isEmpty()) return false;
    const QString sel = it->takeLast();
    Database::exec("DELETE FROM hide_rules WHERE id=(SELECT MAX(id) FROM hide_rules WHERE host=? AND selector=?)",
                   {host, sel});
    bump();
    return true;
}

bool SiteStore::removeHideRule(const QString& host, const QString& selector) {
    auto it = m_hide.find(host);
    if (it == m_hide.end() || !it->removeOne(selector)) return false;
    if (it->isEmpty()) m_hide.erase(it);
    Database::exec("DELETE FROM hide_rules WHERE host=? AND selector=?", {host, selector});
    bump();
    return true;
}

void SiteStore::clearHideRules(const QString& host) {
    m_hide.remove(host);
    Database::exec("DELETE FROM hide_rules WHERE host=?", {host});
    bump();
}

void SiteStore::setZoom(const QString& host, double z) {
    if (host.isEmpty()) return;
    if (qFuzzyCompare(z, 1.0)) {
        m_zoom.remove(host);
        Database::exec("DELETE FROM site_zoom WHERE host=?", {host});
    } else {
        m_zoom.insert(host, z);
        Database::exec("INSERT INTO site_zoom(host,zoom) VALUES(?,?) ON CONFLICT(host) DO UPDATE SET zoom=excluded.zoom",
                       {host, z});
    }
}

QString SiteStore::styleScript() const {
    // { host: "css text" } -- hide rules are compiled to display:none rules.
    QJsonObject map;
    QSet<QString> hosts;
    for (auto it = m_css.begin(); it != m_css.end(); ++it) hosts.insert(it.key());
    for (auto it = m_hide.begin(); it != m_hide.end(); ++it) hosts.insert(it.key());
    for (auto it = m_boosts.begin(); it != m_boosts.end(); ++it) hosts.insert(it.key());
    for (const QString& h : hosts) {
        QString css = m_css.value(h);
        const int bf = m_boosts.value(h, 0);
        if (bf & HideDistractions)
            css += "\n[is='ytd-shorts'],ytd-reel-shelf-renderer,ytd-rich-shelf-renderer[is-shorts],a[title='Shorts'],"
                   "ytd-guide-entry-renderer:has(a[title='Shorts']),ytd-mini-guide-entry-renderer[aria-label='Shorts'],"
                   "ytd-merch-shelf-renderer,ytd-ad-slot-renderer,#related ytd-compact-promoted-video-renderer,"
                   "[aria-label*='Sponsored' i],[id*='sponsor' i],aside[class*='promo' i],div[class*='newsletter' i],"
                   "div[id*='cookie' i],div[class*='cookie-banner' i]{display:none!important}";
        if (bf & CleanFont)
            css += "\nbody,body *:not(code):not(pre):not(kbd):not(samp):not([class*='icon' i]):not(i){"
                   "font-family:'Segoe UI Variable Text','Segoe UI',system-ui,sans-serif!important}";
        if (bf & ForceLight) css += "\nhtml{filter:none!important;color-scheme:light!important}";
        if (bf & ForceDark)  css += "\nhtml{filter:invert(1) hue-rotate(180deg)!important;background:#fff}"
                                    "\nimg,video,picture,canvas,svg image,[style*='background-image']{filter:invert(1) hue-rotate(180deg)!important}";
        const QStringList sels = m_hide.value(h);
        if (!sels.isEmpty()) css += "\n" + sels.join(",\n") + "{display:none!important}";
        map.insert(h, css);
    }
    const QString data = QString::fromUtf8(QJsonDocument(map).toJson(QJsonDocument::Compact));
    return QStringLiteral(R"JS((function(S){
  var h = location.hostname.replace(/^www\./, ''), parts = [];
  for (var k in S) { if (h === k || h.endsWith('.' + k)) parts.push(S[k]); }
  function apply() {
    var el = document.getElementById('__sb_site_style');
    if (!parts.length) { if (el) el.textContent = ''; return; }
    if (!el) {
      var root = document.head || document.documentElement;
      if (!root) return;
      el = document.createElement('style'); el.id = '__sb_site_style'; root.appendChild(el);
    }
    el.textContent = parts.join('\n');
  }
  apply();
  if (document.readyState === 'loading') document.addEventListener('DOMContentLoaded', apply, {once: true});
})()JS") + data + ");";
}

} // namespace sb
