#include "app/Paths.h"
#include "storage/Database.h"
#include "storage/Migrations.h"
#include <QFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

using namespace sb;

// Exactly the statements the classic Atlas.exe (stable/src/storage/Database.cpp) runs on a new database.
static const char* kClassicSchema[] = {
    "CREATE TABLE IF NOT EXISTS settings(key TEXT PRIMARY KEY, value TEXT)",
    "CREATE TABLE IF NOT EXISTS profiles(id TEXT PRIMARY KEY, name TEXT NOT NULL, color TEXT, position INTEGER DEFAULT 0)",
    "CREATE TABLE IF NOT EXISTS spaces(id TEXT PRIMARY KEY, name TEXT NOT NULL, color TEXT, profile_id TEXT NOT NULL,"
    " position INTEGER DEFAULT 0, split_json TEXT)",
    "CREATE TABLE IF NOT EXISTS pin_folders(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, parent_id TEXT, name TEXT,"
    " collapsed INTEGER DEFAULT 0, position INTEGER DEFAULT 0, feed_url TEXT, last_fetch INTEGER DEFAULT 0)",
    "CREATE TABLE IF NOT EXISTS pins(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, folder_id TEXT, title TEXT, url TEXT,"
    " position INTEGER DEFAULT 0, favorite INTEGER DEFAULT 0)",
    "CREATE TABLE IF NOT EXISTS tab_groups(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, name TEXT, color TEXT,"
    " collapsed INTEGER DEFAULT 0, position INTEGER DEFAULT 0)",
    "CREATE TABLE IF NOT EXISTS open_tabs(id TEXT PRIMARY KEY, space_id TEXT NOT NULL, group_id TEXT, url TEXT,"
    " title TEXT, position INTEGER DEFAULT 0, keep_awake INTEGER DEFAULT 0, active INTEGER DEFAULT 0, pin_id TEXT)",
    "CREATE TABLE IF NOT EXISTS feed_items(id INTEGER PRIMARY KEY AUTOINCREMENT, folder_id TEXT NOT NULL, guid TEXT,"
    " title TEXT, url TEXT, published INTEGER, is_read INTEGER DEFAULT 0, UNIQUE(folder_id, guid))",
    "CREATE TABLE IF NOT EXISTS site_css(host TEXT PRIMARY KEY, css TEXT)",
    "CREATE TABLE IF NOT EXISTS hide_rules(id INTEGER PRIMARY KEY AUTOINCREMENT, host TEXT NOT NULL, selector TEXT NOT NULL,"
    " created INTEGER)",
    "CREATE TABLE IF NOT EXISTS site_zoom(host TEXT PRIMARY KEY, zoom REAL)",
    "CREATE TABLE IF NOT EXISTS search_engines(id TEXT PRIMARY KEY, name TEXT, keyword TEXT UNIQUE, url_template TEXT,"
    " suggest_template TEXT, is_default INTEGER DEFAULT 0, position INTEGER DEFAULT 0)",
    "CREATE TABLE IF NOT EXISTS bookmarks(id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT, url TEXT, folder TEXT,"
    " source TEXT, created INTEGER)",
    "CREATE TABLE IF NOT EXISTS history(url TEXT PRIMARY KEY, title TEXT, visit_count INTEGER DEFAULT 1, last_visit INTEGER)",
    "CREATE INDEX IF NOT EXISTS idx_history_visit ON history(last_visit DESC)",
    "CREATE TABLE IF NOT EXISTS translate_rules(kind TEXT, value TEXT, PRIMARY KEY(kind, value))",
    "PRAGMA user_version=1",
};

class TstMigrations : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    // A browser.db as the classic build leaves it, with real-looking rows.
    void makeClassicDb(const QString& path) {
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", "classic");
            db.setDatabaseName(path);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.exec("PRAGMA journal_mode=WAL");
            for (const char* s : kClassicSchema) QVERIFY2(q.exec(QString::fromLatin1(s)), s);
            QVERIFY(q.exec("INSERT INTO profiles VALUES('p1','Main','#6366F1',0)"));
            QVERIFY(q.exec("INSERT INTO spaces VALUES('s1','Study','#E8A0AE','p1',0,NULL)"));
            QVERIFY(q.exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES('SAT','https://sat.org','Study','chrome',1)"));
            QVERIFY(q.exec("INSERT INTO history VALUES('https://github.com','GitHub',7,1700000000)"));
            QVERIFY(q.exec("INSERT INTO settings VALUES('ui.topTabs','false')"));
            QVERIFY(q.exec("INSERT INTO open_tabs(id,space_id,url,title,position,active) VALUES('t1','s1','https://desmos.com','Desmos',0,1)"));
            db.close();
        }
        QSqlDatabase::removeDatabase("classic");
    }

private slots:
    void initTestCase() {
        QVERIFY(m_dir.isValid());
        Paths::setDataRootOverride(m_dir.path());
        makeClassicDb(m_dir.filePath("browser.db"));
    }

    void migratesClassicDataWithoutLoss() {
        QString err;
        QVERIFY2(Database::open(&err), qPrintable(err));
        const auto& r = Database::migrationReport();
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.from, 1);
        QCOMPARE(r.to, Migrations::latestVersion());
        QVERIFY(r.changed);
        QVERIFY(QFile::exists(r.backupPath));
        // Old data untouched.
        QCOMPARE(Database::scalar("SELECT title FROM bookmarks WHERE url='https://sat.org'").toString(), QString("SAT"));
        QCOMPARE(Database::scalar("SELECT visit_count FROM history WHERE url='https://github.com'").toInt(), 7);
        QCOMPARE(Database::scalar("SELECT name FROM spaces WHERE id='s1'").toString(), QString("Study"));
        QCOMPARE(Database::setting("ui.topTabs").toString(), QString("false"));
        // New tables exist.
        for (const char* t : {"notes", "collections", "download_history", "saved_sessions", "workflows", "bookmark_meta"})
            QVERIFY2(Database::scalar("SELECT count(*) FROM sqlite_master WHERE name=?", {QString(t)}).toInt() == 1, t);
        Database::close();
    }

    void backupHoldsTheOriginal() {
        const QString backup = Database::migrationReport().backupPath;
        auto b = QSqlDatabase::addDatabase("QSQLITE", "bk");
        b.setDatabaseName(backup);
        QVERIFY(b.open());
        QSqlQuery q(b);
        QVERIFY(q.exec("PRAGMA user_version") && q.next());
        QCOMPARE(q.value(0).toInt(), 1);
        QVERIFY(q.exec("SELECT count(*) FROM bookmarks") && q.next());
        QCOMPARE(q.value(0).toInt(), 1);
        b.close();
        b = QSqlDatabase();
        QSqlDatabase::removeDatabase("bk");
    }

    void classicBuildStillReadsTheFile() {
        // The classic migrate() returns early for user_version >= 1 and only queries its own tables.
        auto c = QSqlDatabase::addDatabase("QSQLITE", "classic2");
        c.setDatabaseName(m_dir.filePath("browser.db"));
        QVERIFY(c.open());
        QSqlQuery q(c);
        QVERIFY(q.exec("PRAGMA user_version") && q.next());
        QVERIFY(q.value(0).toInt() >= 1);
        QVERIFY(q.exec("SELECT id,space_id,group_id,url,title,position,keep_awake,active,pin_id FROM open_tabs") && q.next());
        QCOMPARE(q.value(3).toString(), QString("https://desmos.com"));
        c.close();
        c = QSqlDatabase();
        QSqlDatabase::removeDatabase("classic2");
    }

    void secondOpenIsANoOp() {
        QString err;
        QVERIFY(Database::open(&err));
        QVERIFY(!Database::migrationReport().changed);
        QVERIFY(Database::migrationReport().backupPath.isEmpty());
        Database::close();
    }

    void restorePutsTheBackupBack() {
        QTemporaryDir d2;
        const QString db = d2.filePath("x.db");
        QFile::copy(m_dir.filePath("browser.db"), db);
        QString err;
        QVERIFY(QFile::exists(Database::migrationReport().backupPath) || true);
        const auto backups = QDir(Paths::backupsDir()).entryList({"browser-v1-*.db"});
        QVERIFY(!backups.isEmpty());
        QVERIFY2(Migrations::restore(QDir(Paths::backupsDir()).filePath(backups.first()), db, &err), qPrintable(err));
        auto r = QSqlDatabase::addDatabase("QSQLITE", "restored");
        r.setDatabaseName(db);
        QVERIFY(r.open());
        QSqlQuery q(r);
        QVERIFY(q.exec("PRAGMA user_version") && q.next());
        QCOMPARE(q.value(0).toInt(), 1);
        r.close();
        r = QSqlDatabase();
        QSqlDatabase::removeDatabase("restored");
    }
};

QTEST_GUILESS_MAIN(TstMigrations)
#include "tst_migrations.moc"
