#include "app/Edition.h"
#include "app/Paths.h"
#include "storage/Database.h"
#include <QTemporaryDir>
#include <QtTest>

using namespace sb;

class TstEdition : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;
private slots:
    void initTestCase() {
        Paths::setDataRootOverride(m_dir.path());
        QString err;
        QVERIFY2(Database::open(&err), qPrintable(err));
    }
    void cleanupTestCase() { Database::close(); }

    void featureGating() {
        QVERIFY(!EditionPolicy::allows(Edition::Minimal, Feature::PresetThemes));
        QVERIFY(EditionPolicy::allows(Edition::Balanced, Feature::PresetThemes));
        QVERIFY(!EditionPolicy::allows(Edition::Balanced, Feature::CustomTheme));
        QVERIFY(EditionPolicy::allows(Edition::Premium, Feature::CustomTheme));
        QVERIFY(EditionPolicy::allows(Edition::Premium, Feature::BookmarkCollections));   // Premium includes Balanced
        QVERIFY(!EditionPolicy::allows(Edition::Minimal, Feature::Workflows));
    }
    void idsRoundTrip() {
        for (Edition e : {Edition::Minimal, Edition::Balanced, Edition::Premium})
            QCOMPARE(EditionPolicy::fromId(EditionPolicy::id(e)), e);
        QCOMPARE(EditionPolicy::fromId("garbage", Edition::Minimal), Edition::Minimal);
    }
    void incompatibleKeys() {
        const QStringList keys{"appearance.custom.accent", "appearance.preset", "ntp.widgets.focus", "ui.topTabs", "keys.split"};
        QCOMPARE(EditionPolicy::incompatibleKeys(keys, Edition::Premium), QStringList{});
        QCOMPARE(EditionPolicy::incompatibleKeys(keys, Edition::Balanced),
                 (QStringList{"appearance.custom.accent", "ntp.widgets.focus"}));
        QCOMPARE(EditionPolicy::incompatibleKeys(keys, Edition::Minimal),
                 (QStringList{"appearance.custom.accent", "appearance.preset", "ntp.widgets.focus"}));
    }
    void motion() {
        QCOMPARE(EditionPolicy::motionMs(Edition::Premium, 200, false), 200);
        QVERIFY(EditionPolicy::motionMs(Edition::Minimal, 200, false) <= 80);
        QCOMPARE(EditionPolicy::motionMs(Edition::Balanced, 200, true), 0);
    }
    void hardwareRecommendation() {
        QCOMPARE(EditionPolicy::recommended(4096, 4), Edition::Minimal);
        QCOMPARE(EditionPolicy::recommended(8192, 4), Edition::Balanced);
        QVERIFY(!EditionPolicy::recommendationReason(4096, 4, Edition::Premium).isEmpty());
        QVERIFY(EditionPolicy::recommendationReason(16384, 8, Edition::Premium).isEmpty());
    }

    void switchPreserveKeepsSettings() {
        auto* m = EditionManager::instance();
        m->chooseInitial(Edition::Premium);
        Database::setSetting("appearance.custom.accent", "#FF0000");
        QVERIFY(m->requestSwitch(Edition::Minimal, EditionManager::SwitchPolicy::Preserve));
        m->load();                                       // what the next start-up does
        QCOMPARE(m->edition(), Edition::Minimal);
        QCOMPARE(m->justSwitchedFrom(), int(Edition::Premium));
        QVERIFY(!m->setting("appearance.custom.accent").isValid());          // inactive in Minimal...
        QCOMPARE(Database::setting("appearance.custom.accent").toString(), QString("#FF0000"));   // ...but kept
        QVERIFY(m->requestSwitch(Edition::Premium, EditionManager::SwitchPolicy::Preserve));
        m->load();
        QCOMPARE(m->setting("appearance.custom.accent").toString(), QString("#FF0000"));   // restored
    }

    void switchResetRemovesOnlyIncompatible() {
        auto* m = EditionManager::instance();
        Database::exec("INSERT INTO bookmarks(title,url) VALUES('Keep me','https://example.org')");
        Database::exec("INSERT INTO history(url,title,visit_count,last_visit) VALUES('https://example.org','Ex',1,1)");
        Database::setSetting("ui.topTabs", true);
        Database::setSetting("appearance.preset", "aurora");
        QVERIFY(m->requestSwitch(Edition::Minimal, EditionManager::SwitchPolicy::ResetIncompatible));
        m->load();
        QVERIFY(!Database::setting("appearance.custom.accent").isValid());
        QVERIFY(!Database::setting("appearance.preset").isValid());
        QCOMPARE(Database::setting("ui.topTabs").toBool(), true);                 // shared settings stay
        QCOMPARE(Database::scalar("SELECT count(*) FROM bookmarks").toInt(), 1);   // browsing data never touched
        QCOMPARE(Database::scalar("SELECT count(*) FROM history").toInt(), 1);
    }

    void leanStates() {
        auto* m = EditionManager::instance();
        m->setMinimalLean(true);
        QVERIFY(m->leanActive());
        QVERIFY(m->reducedMotion());
        m->setMinimalLean(false);
        QVERIFY(!m->leanActive());
    }
};

QTEST_GUILESS_MAIN(TstEdition)
#include "tst_edition.moc"
