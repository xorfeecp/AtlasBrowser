#include "app/Paths.h"
#include "features/Search.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include <QTemporaryDir>
#include <QtTest>

using namespace sb;

// One bookmark store: pins inside bookmark roots. The star, the bookmarks popover, the sidebar drawer, Ctrl+K and the
// New Tab row all read it, so these checks pin down what each of them relies on.
class TstBookmarks : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
    QString m_space;
private slots:
    void initTestCase() {
        Paths::setDataRootOverride(m_dir.path());
        QString err;
        QVERIFY2(Database::open(&err), qPrintable(err));
        Workspace::instance()->load();
        Workspace::instance()->ensureDefaultWorkspaces();
        QVERIFY(!Workspace::instance()->spaces().isEmpty());
        m_space = Workspace::instance()->spaces().first().id;
    }
    void cleanupTestCase() { Database::close(); }

    void rootIsMadeOnceAndKept() {
        auto* ws = Workspace::instance();
        const PinFolder a = ws->ensureBookmarksRoot(m_space);
        const PinFolder b = ws->ensureBookmarksRoot(m_space);
        QVERIFY(!a.id.isEmpty());
        QCOMPARE(a.id, b.id);
        QVERIFY(ws->isBookmarkRoot(ws->folder(a.id)));
        ws->load();                                              // after a restart
        QCOMPARE(ws->ensureBookmarksRoot(m_space).id, a.id);
        QCOMPARE(ws->bookmarkRoots(m_space).size(), 1);
    }
    void bookmarkMatchesTheSamePage() {
        auto* ws = Workspace::instance();
        const PinFolder root = ws->ensureBookmarksRoot(m_space);
        ws->addPin(m_space, "Atlas docs", "https://www.example.com/docs/", root.id);
        QVERIFY(!ws->bookmarkForUrl(m_space, QUrl("https://example.com/docs")).id.isEmpty());
        QVERIFY(!ws->bookmarkForUrl(m_space, QUrl("https://www.example.com/docs/#intro")).id.isEmpty());
        QVERIFY(ws->bookmarkForUrl(m_space, QUrl("https://example.com/other")).id.isEmpty());
    }
    void nestedFoldersCountPinnedDoNot() {
        auto* ws = Workspace::instance();
        const PinFolder root = ws->ensureBookmarksRoot(m_space);
        const PinFolder study = ws->addFolder(m_space, "Study", root.id);
        const PinFolder maths = ws->addFolder(m_space, "Maths", study.id);
        ws->addPin(m_space, "Vectors", "https://example.org/vectors", maths.id);
        ws->addPin(m_space, "Pinned site", "https://pinned.example.net/");      // Pinned section, not a bookmark
        QVERIFY(ws->isInBookmarks(maths.id));
        QVERIFY(!ws->bookmarkForUrl(m_space, QUrl("https://example.org/vectors")).id.isEmpty());
        QVERIFY(ws->bookmarkForUrl(m_space, QUrl("https://pinned.example.net/")).id.isEmpty());
        // Moving the folder out of the root takes its bookmarks out too (the cache follows folder changes).
        PinFolder moved = ws->folder(study.id);
        moved.parentId.clear();
        ws->updateFolder(moved);
        QVERIFY(!ws->isInBookmarks(maths.id));
        QVERIFY(ws->bookmarkForUrl(m_space, QUrl("https://example.org/vectors")).id.isEmpty());
        moved.parentId = root.id;
        ws->updateFolder(moved);
        QVERIFY(ws->isInBookmarks(maths.id));
    }
    void persistsAcrossRestart() {
        auto* ws = Workspace::instance();
        const int before = int(ws->bookmarks(m_space).size());
        QVERIFY(before >= 2);
        ws->load();
        QCOMPARE(int(ws->bookmarks(m_space).size()), before);
    }
    void removeFolderRemovesItsBookmarks() {
        auto* ws = Workspace::instance();
        const PinFolder root = ws->ensureBookmarksRoot(m_space);
        const PinFolder tmp = ws->addFolder(m_space, "Temp", root.id);
        ws->addPin(m_space, "Gone soon", "https://gone.example.com/", tmp.id);
        QVERIFY(!ws->bookmarkForUrl(m_space, QUrl("https://gone.example.com/")).id.isEmpty());
        ws->removeFolder(tmp.id);
        QVERIFY(ws->bookmarkForUrl(m_space, QUrl("https://gone.example.com/")).id.isEmpty());
    }
    void searchFindsBookmarksOnce() {
        Database::exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES(?,?,?,?,?)",
                       {"Atlas docs (imported copy)", "https://example.com/docs/", "Firefox", "Firefox", 0});
        const auto hits = Search::instance()->bookmarkMatches("docs", 10);
        int docs = 0;
        for (const auto& h : hits) if (h.url.contains("example.com/docs")) ++docs;
        QCOMPARE(docs, 1);                                       // the same page is listed once
        QVERIFY(!Search::instance()->bookmarkMatches("vectors", 5).isEmpty());
    }
};

QTEST_GUILESS_MAIN(TstBookmarks)
#include "tst_bookmarks.moc"
