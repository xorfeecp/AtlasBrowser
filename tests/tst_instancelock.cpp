#include "InstanceLock.h"
#include <QTemporaryDir>
#include <QtTest>

using atlas::InstanceLock;

class TstInstanceLock : public QObject {
    Q_OBJECT
private slots:
    void sameBuildSharesTheLock() {
        QTemporaryDir dir;
        InstanceLock a, b;
        QCOMPARE(a.acquire(dir.path(), InstanceLock::Build::Redesign, false), InstanceLock::Result::Acquired);
        // A second process of the same build (private window, torn-off tab) may run alongside.
        QCOMPARE(b.acquire(dir.path(), InstanceLock::Build::Redesign, false), InstanceLock::Result::Acquired);
    }
    void otherBuildIsRefused_classicFirst() {
        QTemporaryDir dir;
        InstanceLock classic, redesign;
        QCOMPARE(classic.acquire(dir.path(), InstanceLock::Build::Classic, false), InstanceLock::Result::Acquired);
        QCOMPARE(redesign.acquire(dir.path(), InstanceLock::Build::Redesign, false), InstanceLock::Result::OtherBuildRunning);
        QVERIFY(!redesign.held());
    }
    void otherBuildIsRefused_redesignFirst() {
        QTemporaryDir dir;
        InstanceLock classic, redesign;
        QCOMPARE(redesign.acquire(dir.path(), InstanceLock::Build::Redesign, false), InstanceLock::Result::Acquired);
        QCOMPARE(classic.acquire(dir.path(), InstanceLock::Build::Classic, false), InstanceLock::Result::OtherBuildRunning);
    }
    void releaseLetsTheOtherBuildIn() {
        QTemporaryDir dir;
        InstanceLock classic, redesign;
        QCOMPARE(classic.acquire(dir.path(), InstanceLock::Build::Classic, false), InstanceLock::Result::Acquired);
        classic.release();
        QCOMPARE(redesign.acquire(dir.path(), InstanceLock::Build::Redesign, false), InstanceLock::Result::Acquired);
    }
    void allSecondariesMustExit() {
        QTemporaryDir dir;
        InstanceLock c1, c2, r;
        QCOMPARE(c1.acquire(dir.path(), InstanceLock::Build::Classic, false), InstanceLock::Result::Acquired);
        QCOMPARE(c2.acquire(dir.path(), InstanceLock::Build::Classic, false), InstanceLock::Result::Acquired);
        c1.release();
        QCOMPARE(r.acquire(dir.path(), InstanceLock::Build::Redesign, false), InstanceLock::Result::OtherBuildRunning);
        c2.release();
        QCOMPARE(r.acquire(dir.path(), InstanceLock::Build::Redesign, false), InstanceLock::Result::Acquired);
    }
};

QTEST_GUILESS_MAIN(TstInstanceLock)
#include "tst_instancelock.moc"
