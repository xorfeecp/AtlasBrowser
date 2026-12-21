#include "app/Paths.h"
#include "features/Search.h"
#include "storage/Database.h"
#include <QTemporaryDir>
#include <QtTest>

using namespace sb;

// The Ctrl+K / address-bar contract: @yt and @gh shortcuts, Google for plain text, URLs stay URLs, "> cmd" commands.
class TstSearch : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
private slots:
    void initTestCase() {
        Paths::setDataRootOverride(m_dir.path());
        QString err;
        QVERIFY2(Database::open(&err), qPrintable(err));
        Search::instance()->load();
    }
    void cleanupTestCase() { Database::close(); }

    void youtubeShortcut() {
        const auto r = Search::instance()->resolve("@yt lofi beats");
        QCOMPARE(r.url.host(), QString("www.youtube.com"));
        QVERIFY(r.url.toString(QUrl::FullyEncoded).contains("search_query=lofi%20beats"));
    }
    void githubShortcut() {
        const auto r = Search::instance()->resolve("@gh atlas");
        QCOMPARE(r.url.toString(), QString("https://github.com/search?q=atlas"));
        QCOMPARE(Search::instance()->resolve("@gh").url.toString(), QString("https://github.com"));
    }
    void plainTextIsGoogle() {
        const auto r = Search::instance()->resolve("photosynthesis diagram");
        QCOMPARE(r.url.host(), QString("www.google.com"));
        QVERIFY(r.url.toString(QUrl::FullyEncoded).contains("q=photosynthesis%20diagram"));
    }
    void urlsStayUrls() {
        QCOMPARE(Search::instance()->resolve("github.com/xorfeecp").url.host(), QString("github.com"));
        QVERIFY(Search::looksLikeUrl("localhost:8080"));
        QVERIFY(!Search::looksLikeUrl("hello world"));
    }
    void commands() {
        const auto r = Search::instance()->resolve("> split");
        QCOMPARE(r.kind, Search::Resolved::Command);
        QCOMPARE(r.command, QString("split"));
    }
};

QTEST_GUILESS_MAIN(TstSearch)
#include "tst_search.moc"
