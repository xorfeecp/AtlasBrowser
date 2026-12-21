#pragma once
#include <QObject>
#include <QHash>
#include <QStringList>
#include <QUrl>

namespace sb {

// Per-site customisation: custom CSS ("Your own style for a site"),
// Hide Anything rules, and remembered zoom. Builds the document-created
// script that applies CSS + hide rules before first paint.
class SiteStore : public QObject {
    Q_OBJECT
public:
    static SiteStore* instance();
    void load();

    static QString hostKey(const QUrl& url);   // "news.ycombinator.com" (www. stripped)

    QString css(const QString& host) const { return m_css.value(host); }
    void setCss(const QString& host, const QString& css);

    QStringList hideRules(const QString& host) const { return m_hide.value(host); }
    void addHideRule(const QString& host, const QString& selector);
    bool undoLastHideRule(const QString& host);
    void clearHideRules(const QString& host);
    bool removeHideRule(const QString& host, const QString& selector);   // one rule (Hidden Elements manager)

    // Site Boosts presets: bit0 hide Shorts & distractions, bit1 clean font, bit2 force light, bit3 force dark.
    enum Boost { HideDistractions = 1, CleanFont = 2, ForceLight = 4, ForceDark = 8 };
    int boosts(const QString& host) const { return m_boosts.value(host, 0); }
    void setBoosts(const QString& host, int flags);
    void resetSite(const QString& host);       // custom CSS + hidden elements + boost presets

    double zoom(const QString& host) const { return m_zoom.value(host, 1.0); }
    void setZoom(const QString& host, double z);

    // JS registered with AddScriptToExecuteOnDocumentCreated; also safe to
    // ExecuteScript on a live page to refresh styles in place.
    QString styleScript() const;
    int revision() const { return m_revision; }

signals:
    void stylesChanged();

private:
    SiteStore() = default;
    void bump();
    static QString boostsDir();                                   // %LOCALAPPDATA%/Atlas/Boosts
    static void writeCssFile(const QString& host, const QString& css);
    QHash<QString, QString> m_css;
    QHash<QString, QStringList> m_hide;
    QHash<QString, double> m_zoom;
    QHash<QString, int> m_boosts;
    int m_revision = 0;
};

} // namespace sb
