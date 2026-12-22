#pragma once
#include <QObject>
#include <QStringList>
#include <QSet>
#include <memory>
#include <string>
#include <unordered_set>

class QNetworkAccessManager;

namespace sb {

// Network-layer ad & tracker blocker used from WebView2's WebResourceRequested.
//
// Filter lists (EasyList, EasyPrivacy, Peter Lowe's hosts by default) are
// downloaded to %LOCALAPPDATA%\Atlas\filters\, compiled once into a
// flat host list (compiled.txt) and loaded into a hash set on a worker thread.
// Lookups walk the label suffixes of the request host, so a check costs a
// handful of hash probes. Supported syntax: hosts files, plain domains,
// `||domain^` network rules, and `@@||domain^` exceptions. Cosmetic and
// path-pattern rules are intentionally skipped (speed > completeness).
class AdBlocker : public QObject {
    Q_OBJECT
public:
    static AdBlocker* instance();

    void start();                   // load compiled list, refresh stale lists in background
    void updateLists(bool force);   // re-download + recompile

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);

    bool isSiteAllowed(const QString& pageHost) const { return m_allowedSites.contains(pageHost); }
    void setSiteAllowed(const QString& pageHost, bool allowed);

    // requestHost/pageHost lower-case. Same-site requests are never blocked.
    bool shouldBlock(const QString& requestHost, const QString& pageHost) const;
    // The big ad and tracker networks, watched by WebView2 itself (a URL filter per host), so only their requests
    // come to Atlas. Thorough mode (Settings, off by default) watches every request against the full lists instead,
    // which makes every request of every page wait on Atlas's UI thread: slower pages and video.
    static QStringList coreHosts();
    static bool thorough();
    int ruleCount() const;

    QStringList listUrls() const { return m_listUrls; }
    void setListUrls(const QStringList& urls);

signals:
    void listsUpdated(int rules);

private:
    AdBlocker() = default;
    struct Rules {
        std::unordered_set<std::string> block;
        std::unordered_set<std::string> allow;
    };
    static std::shared_ptr<Rules> compile(const QStringList& files, const QString& outPath);
    static std::shared_ptr<Rules> loadCompiled(const QString& path);
    void install(std::shared_ptr<Rules> r);
    QString filterDir() const;

    std::shared_ptr<const Rules> m_rules;
    bool m_enabled = true;
    QSet<QString> m_allowedSites;
    QStringList m_listUrls;
    QNetworkAccessManager* m_net = nullptr;
};

} // namespace sb
