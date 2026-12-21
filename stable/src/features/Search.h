#pragma once
#include "model/Types.h"
#include <QObject>
#include <QUrl>
#include <QList>

class QNetworkAccessManager;
class QNetworkReply;

namespace sb {

// Search engines + site shortcuts ("yt cats") + live suggestions + history.
class Search : public QObject {
    Q_OBJECT
public:
    static Search* instance();
    void load();

    const QList<SearchEngine>& engines() const { return m_engines; }
    SearchEngine defaultEngine() const;
    void setEngines(const QList<SearchEngine>& engines);   // replaces table

    struct Resolved {
        enum Kind { Url, Command } kind = Url;
        QUrl url;
        QString command;     // for "> split" style input
        QString engineName;  // when a search was made
    };
    // Turns raw omnibox text into a URL (direct, shortcut search or default search)
    // or into an address-bar command.
    Resolved resolve(const QString& input) const;
    static bool looksLikeUrl(const QString& text);

    // Live suggestions for `text` from the engine its keyword picks (or the default).
    void requestSuggestions(const QString& text);

    // History
    void recordVisit(const QUrl& url, const QString& title);
    struct HistoryHit { QString url, title; };
    QList<HistoryHit> historyMatches(const QString& text, int limit = 6) const;
    QList<HistoryHit> bookmarkMatches(const QString& text, int limit = 4) const;

signals:
    void suggestionsReady(const QString& forText, const QStringList& suggestions);

private:
    Search() = default;
    QList<SearchEngine> m_engines;
    QNetworkAccessManager* m_net = nullptr;
    QNetworkReply* m_pending = nullptr;
};

} // namespace sb
