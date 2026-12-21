#include "features/ExtensionManifest.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace sb;

class TstExtManifest : public QObject {
    Q_OBJECT
private slots:
    void mv3() {
        const auto m = ExtensionManifest::parse(R"({"manifest_version":3,"name":"Tester","version":"1.2",)"
R"("action":{"default_popup":"popup.html","default_icon":{"16":"i16.png","48":"i48.png"}},)"
R"("background":{"service_worker":"sw.js"},"permissions":["storage","tabs","sidePanel"],)"
R"("host_permissions":["<all_urls>"],"options_ui":{"page":"opt.html"},)"
"\"content_scripts\":[{\"matches\":[\"https://*/" "*\"],\"js\":[\"cs.js\"]}]}");
        QVERIFY2(m.valid, qPrintable(m.error));
        QCOMPARE(m.popup, QString("popup.html"));
        QCOMPARE(m.iconPath, QString("i48.png"));
        QCOMPARE(m.serviceWorker, QString("sw.js"));
        QCOMPARE(m.options, QString("opt.html"));
        QVERIFY(m.hasContentScripts);
        QCOMPARE(m.hostPermissions, QStringList{"<all_urls>"});
        QCOMPARE(m.unsupportedApis(), QStringList{"sidePanel"});
    }
    void mv2BrowserAction() {
        const auto m = ExtensionManifest::parse(R"({"manifest_version":2,"name":"Old","version":"1",)"
R"("browser_action":{"default_popup":"p.html"},"background":{"scripts":["a.js","b.js"]},)"
"\"permissions\":[\"storage\",\"https://example.com/" "*\"],\"options_page\":\"o.html\"}");
        QVERIFY(m.valid);
        QCOMPARE(m.popup, QString("p.html"));
        QCOMPARE(m.backgroundScripts, (QStringList{"a.js", "b.js"}));
        QCOMPARE(m.hostPermissions, QStringList{QStringLiteral("https://example.com/") + "*"});
        QCOMPARE(m.permissions, QStringList{"storage"});
    }
    void localisedName() {
        QTemporaryDir d;
        QDir().mkpath(d.filePath("_locales/en"));
        QFile msgs(d.filePath("_locales/en/messages.json"));
        QVERIFY(msgs.open(QIODevice::WriteOnly));
        msgs.write(R"({"appName":{"message":"Dark Reader"}})");
        msgs.close();
        QFile man(d.filePath("manifest.json"));
        QVERIFY(man.open(QIODevice::WriteOnly));
        QByteArray bytes;
        bytes.append(char(0xEF)).append(char(0xBB)).append(char(0xBF));     // UTF-8 BOM, as some stores ship it
        bytes.append(R"({"manifest_version":3,"name":"__MSG_appName__","default_locale":"en","version":"4"})");
        man.write(bytes);
        man.close();
        const auto m = ExtensionManifest::read(d.path());
        QVERIFY2(m.valid, qPrintable(m.error));
        QCOMPARE(m.name, QString("Dark Reader"));
    }
    void invalid() {
        QVERIFY(!ExtensionManifest::parse("not json").valid);
        QVERIFY(!ExtensionManifest::parse(R"({"manifest_version":1,"name":"x"})").valid);
        QVERIFY(!ExtensionManifest::read("/nonexistent").valid);
    }
};

QTEST_GUILESS_MAIN(TstExtManifest)
#include "tst_extmanifest.moc"
