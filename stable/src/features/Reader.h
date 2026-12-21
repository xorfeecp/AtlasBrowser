#pragma once
#include <QObject>
#include <QUrl>
#include <functional>

class QNetworkAccessManager;

namespace sb {

class WebView;

// Reading mode: prefers a site's own Markdown (a <link rel="alternate"
// type="text/markdown">, a page.md twin, or /llms.txt on a site root) and falls
// back to extracting the article from the DOM. Produces a self-contained page.
class Reader : public QObject {
    Q_OBJECT
public:
    static Reader* instance();
    using Done = std::function<void(const QString& html)>;
    void build(WebView* page, const QUrl& markdownHint, Done done);

    static QString markdownToHtml(const QString& md);
    static QString wrap(const QString& title, const QString& site, const QString& byline,
                        const QString& bodyHtml, const QString& badge);

private:
    Reader() = default;
    void tryMarkdown(const QList<QUrl>& candidates, int index, std::function<void(const QString&, const QUrl&)> found);
    QNetworkAccessManager* m_net = nullptr;
};

} // namespace sb
