#include "app/BackupManager.h"
#include "app/Paths.h"
#include "storage/Database.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace sb;

class TstBackup : public QObject {
    Q_OBJECT
private slots:
    void roundTrip() {
        QTemporaryDir a, b, out;
        // Source install with some data
        Paths::setDataRootOverride(a.path());
        QString err;
        QVERIFY2(Database::open(&err), qPrintable(err));
        Database::exec("INSERT INTO profiles VALUES('p1','Main','#7C3AED',0)");
        Database::exec("INSERT INTO spaces VALUES('s1','Research','#7C3AED','p1',0,NULL)");
        Database::exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES('arXiv','https://arxiv.org','Research','atlas',1)");
        Database::exec("INSERT INTO history VALUES('https://wikipedia.org','Wikipedia',3,5)");
        Database::exec("INSERT INTO notes VALUES('n1','Ideas','attention','https://arxiv.org','#ai',1,2)");
        Database::setSetting("ui.topTabs", true);
        Database::setSetting("edition.pending", "premium");                  // machine state: must not travel
        QDir().mkpath(a.filePath("Profiles/p1"));
        QFile reg(a.filePath("Profiles/p1/atlas_extensions.json"));
        QVERIFY(reg.open(QIODevice::WriteOnly));
        reg.write(R"({"abcdefghijklmnopabcdefghijklmnop":{"folder":"C:/x","enabled":true}})");
        reg.close();
        const QString file = out.filePath(BackupManager::suggestedFileName());
        const auto ex = BackupManager::exportTo(file);
        QVERIFY2(ex.ok, qPrintable(ex.error));
        QVERIFY(ex.rows >= 6);
        Database::close();

        // Fresh install imports it
        Paths::setDataRootOverride(b.path());
        QVERIFY2(Database::open(&err), qPrintable(err));
        Database::exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES('arXiv','https://arxiv.org','Research','atlas',9)");
        const auto im = BackupManager::importFrom(file);
        QVERIFY2(im.ok, qPrintable(im.error));
        QVERIFY(QFile::exists(im.safetySnapshot));
        QCOMPARE(Database::scalar("SELECT count(*) FROM bookmarks WHERE url='https://arxiv.org'").toInt(), 1);   // no duplicate
        QCOMPARE(Database::scalar("SELECT title FROM history WHERE url='https://wikipedia.org'").toString(), QString("Wikipedia"));
        QCOMPARE(Database::scalar("SELECT name FROM spaces WHERE id='s1'").toString(), QString("Research"));
        QCOMPARE(Database::scalar("SELECT body FROM notes WHERE id='n1'").toString(), QString("attention"));
        QCOMPARE(Database::setting("ui.topTabs").toBool(), true);
        QVERIFY(!Database::setting("edition.pending").isValid());
        QVERIFY(QFile::exists(b.filePath("Profiles/p1/atlas_extensions.json")));
        // Importing twice adds nothing new.
        const auto again = BackupManager::importFrom(file);
        QVERIFY(again.ok);
        QCOMPARE(again.rows, 0);
        Database::close();
    }
    void rejectsOtherFiles() {
        QTemporaryDir d;
        Paths::setDataRootOverride(d.path());
        QString err;
        QVERIFY(Database::open(&err));
        QFile f(d.filePath("x.json"));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{\"hello\":1}");
        f.close();
        QVERIFY(!BackupManager::importFrom(f.fileName()).ok);
        Database::close();
    }
};

QTEST_GUILESS_MAIN(TstBackup)
#include "tst_backup.moc"
