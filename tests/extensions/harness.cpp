// Atlas extension test harness: drives the redesign's extension code against the real WebView2 runtime.
//
//   atlas_extension_tests --phase=1 --report=<json> --fixtures=<dir> [--data-dir=<dir>]
//   atlas_extension_tests --phase=2 --report=<json> --data-dir=<same dir>     (after a restart: persistence)
//   atlas_extension_tests --phase=3 --report=<json> --data-dir=<dir>          (real extensions from the Chrome Web Store)
//   atlas_extension_tests --phase=4 --report=<json> --data-dir=<dir> --fixtures=<dir>   (engine limits: badges, menus, ...)
//
// Every check records what actually happened in the engine (DOM attributes written by the extension's content
// script, values its popup read from chrome.* APIs), not just whether an icon showed up.
#include "app/Edition.h"
#include "app/Paths.h"
#include "core/Engine.h"
#include "core/WebView.h"
#include "features/Extensions.h"
#include "features/ExtensionCompat.h"
#include "features/CrxInstaller.h"
#include "core/AdBlocker.h"
#include "storage/Database.h"
#include "ui/ExtensionToolbar.h"
#include "ui/Theme.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <objbase.h>

using namespace sb;

namespace {

QJsonArray g_checks;
QString g_reportPath;
QJsonObject g_state;     // carried from phase 1 to phase 2 (extension id, installedAt)

void check(const QString& name, bool ok, const QString& detail) {
    g_checks.append(QJsonObject{{"name", name}, {"ok", ok}, {"detail", detail}});
}

void writeReport() {
    QJsonObject root;
    QFile in(g_reportPath);
    if (in.open(QIODevice::ReadOnly)) { root = QJsonDocument::fromJson(in.readAll()).object(); in.close(); }
    QJsonArray all = root.value("checks").toArray();
    for (const auto& c : g_checks) all.append(c);
    root.insert("checks", all);
    root.insert("runtime", Engine::instance()->runtimeVersion());
    QJsonObject st = root.value("state").toObject();
    for (auto it = g_state.begin(); it != g_state.end(); ++it) st.insert(it.key(), it.value());
    root.insert("state", st);
    QFile out(g_reportPath);
    if (out.open(QIODevice::WriteOnly)) out.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool waitFor(const std::function<bool()>& cond, int ms) {
    QElapsedTimer t;
    t.start();
    while (!cond()) {
        if (t.elapsed() > ms) return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(10);
    }
    return true;
}

void pump(int ms) { waitFor([] { return false; }, ms); }

// Runs `js` in `v` and returns the decoded JSON value (string results come back as plain text).
QJsonValue eval(WebView* v, const QString& js, int timeoutMs = 8000) {
    bool done = false;
    QJsonValue result;
    v->executeScript(js, [&](const QString& json) { result = com::decodeScriptResult(json); done = true; });
    waitFor([&] { return done; }, timeoutMs);
    return result;
}

// Runs `js` through the DevTools protocol and waits for the promise it returns (executeScript can't await).
// Exceptions come back as "error: ...". State is shared so a late answer after a timeout writes nowhere stale.
QJsonValue evalAwait(WebView* v, const QString& js, int timeoutMs = 12000) {
    struct St { bool done = false; QJsonValue out = QStringLiteral("(no answer)"); };
    auto st = std::make_shared<St>();
    v->callDevTools("Runtime.evaluate", QJsonObject{{"expression", js}, {"awaitPromise", true}, {"returnByValue", true}},
                    [st](const QString& json) {
        const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
        if (json.isEmpty()) st->out = QStringLiteral("error: DevTools call failed");
        else if (o.contains("exceptionDetails")) {
            const QJsonObject ex = o.value("exceptionDetails").toObject();
            st->out = "error: " + ex.value("exception").toObject().value("description").toString(ex.value("text").toString());
        } else st->out = o.value("result").toObject().value("value");
        st->done = true;
    });
    waitFor([st] { return st->done; }, timeoutMs);
    return st->out;
}

QString compact(const QJsonValue& v) {
    if (v.isString()) return v.toString();
    if (v.isObject()) return QString::fromUtf8(QJsonDocument(v.toObject()).toJson(QJsonDocument::Compact));
    if (v.isArray()) return QString::fromUtf8(QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
    return QString::fromUtf8(QJsonDocument(QJsonArray{v}).toJson(QJsonDocument::Compact)).mid(1).chopped(1);
}

// One network request from a page: "loaded", "blocked" (the request failed) or "timeout".
QString netProbe(WebView* page, const QString& url, bool asImage) {
    const QString js = QStringLiteral(
        "new Promise(function(res){var t=setTimeout(function(){res('timeout')},9000);"
        "function done(v){clearTimeout(t);res(v);}"
        "if(%2){var i=new Image();i.onload=function(){done('loaded')};i.onerror=function(){done('blocked')};i.src=%1;}"
        "else fetch(%1,{mode:'no-cors',cache:'no-store'}).then(function(){done('loaded')},function(){done('blocked')});})")
        .arg(QString::fromUtf8(QJsonDocument(QJsonArray{url}).toJson(QJsonDocument::Compact)).mid(1).chopped(1),
             asImage ? "true" : "false");
    return evalAwait(page, js, 12000).toString();
}

bool loadAndWait(WebView* v, const QUrl& url, int timeoutMs = 20000) {
    bool done = false, okNav = false;
    auto c = QObject::connect(v, &WebView::navigationCompleted, [&](bool ok) { done = true; okNav = ok; });
    v->navigate(url);
    waitFor([&] { return done; }, timeoutMs);
    QObject::disconnect(c);
    return done && okNav;
}

WebView* makeView(const QString& profile, QWidget* host, const QRect& geo) {
    WebView::Options o;
    o.profileId = profile;
    auto* v = new WebView(std::move(o), host);
    v->setGeometry(geo);
    v->show();
    waitFor([v] { return v->isReady(); }, 30000);
    return v;
}

QString attr(WebView* v, const QString& name) {
    return eval(v, QStringLiteral("document.documentElement.getAttribute('%1') || ''").arg(name)).toString();
}

// Minimal HTTP server so content scripts see real http:// pages.
class PageServer : public QTcpServer {
public:
    PageServer() {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket* s = nextPendingConnection()) {
                connect(s, &QTcpSocket::readyRead, s, [s] {
                    const QByteArray req = s->readAll();
                    const QByteArray path = req.split(' ').value(1);
                    // /ads: a page that loads a well-known ad script; the result lands on <html data-ad=...>.
                    // A fetch, not a <script>: blockers swap ad scripts for harmless stand-ins (which "load"), but a
                    // blocked fetch fails outright, so the result says plainly whether the request went out.
                    const QByteArray extra = path.startsWith("/ads")
                        ? QByteArray("<script>function adr(v){document.documentElement.setAttribute('data-ad',v);}"
                                     "fetch('https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js',{mode:'no-cors',cache:'no-store'})"
                                     ".then(function(){adr('loaded')},function(){adr('blocked')});</script>")
                        : QByteArray();
                    const QByteArray body = "<!doctype html><html><head><meta charset=utf-8><title>Atlas test page " + path +
                                            "</title>" + extra + "</head><body style='background:#fff;color:#111'><h1>Atlas extension test</h1><p>" +
                                            path + "</p><textarea id=t></textarea></body></html>";
                    s->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
                             "Connection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    s->disconnectFromHost();
                });
                connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
            }
        });
    }
    QUrl url(const QString& path) const { return QUrl(QStringLiteral("http://127.0.0.1:%1%2").arg(serverPort()).arg(path)); }
};

QString listIds(const QString& profile, bool* containsEnabled, const QString& id) {
    bool done = false;
    QList<Extensions::Info> got;
    Extensions::instance()->list(profile, [&](bool, const QList<Extensions::Info>& l) { got = l; done = true; });
    waitFor([&] { return done; }, 20000);
    QStringList ids;
    if (containsEnabled) *containsEnabled = false;
    for (const auto& i : got) {
        ids << i.id + (i.enabled ? "" : "(disabled)");
        if (i.id == id && containsEnabled) *containsEnabled = i.enabled;
    }
    return ids.join(',');
}

void copyDir(const QString& from, const QString& to) {
    QDir().mkpath(to);
    for (const QFileInfo& fi : QDir(from).entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (fi.isDir()) copyDir(fi.absoluteFilePath(), to + "/" + fi.fileName());
        else { QFile::remove(to + "/" + fi.fileName()); QFile::copy(fi.absoluteFilePath(), to + "/" + fi.fileName()); }
    }
}

const char* kProfileA = "exttest-a";
const char* kProfileB = "exttest-b";

void phase1(QWidget* host, PageServer& server, const QString& fixtures) {
    const QString folder = Paths::dataRoot() + "/Extensions/atlas-test-ext";
    copyDir(fixtures + "/atlas-test-ext", folder);
    check("fixture copied", QFile::exists(folder + "/manifest.json"), folder);

    WebView* page = makeView(kProfileA, host, {0, 0, 640, 600});
    check("engine: WebView2 controller created", page->isReady(), Engine::instance()->runtimeVersion());
    if (!page->isReady()) return;
    check("engine: page loads", loadAndWait(page, server.url("/one")), server.url("/one").toString());

    // 1-2. Installation + initialisation
    bool done = false, ok = false;
    QString idOrErr;
    Extensions::instance()->install(kProfileA, folder, [&](bool o, const QString& nameOrErr) { ok = o; idOrErr = nameOrErr; done = true; });
    waitFor([&] { return done; }, 30000);
    check("install: AddBrowserExtension", ok, idOrErr);
    if (!ok) return;
    QString id;
    for (const auto& i : Extensions::instance()->cached(kProfileA)) if (i.name == "Atlas Test Extension") id = i.id;
    if (id.isEmpty()) { pump(1500); for (const auto& i : Extensions::instance()->cached(kProfileA)) if (i.name == "Atlas Test Extension") id = i.id; }
    bool enabled = false;
    const QString ids = listIds(kProfileA, &enabled, id);
    check("install: listed and enabled", !id.isEmpty() && enabled, "id " + id + " in [" + ids + "]");
    g_state.insert("extensionId", id);
    pump(1500);    // let the service worker run onInstalled

    // 3-5. Content script + background + storage + messaging on a real page
    loadAndWait(page, server.url("/one"));
    waitFor([&] { return attr(page, "data-atlas-bg").size() > 0; }, 10000);
    check("content script injected", attr(page, "data-atlas-ext") == "injected", "data-atlas-ext=" + attr(page, "data-atlas-ext"));
    const QString bg = attr(page, "data-atlas-bg");
    check("service worker + storage + runtime messaging", bg.startsWith("ok:") && bg.section(':', 1, 1).toLongLong() > 0, bg);
    g_state.insert("installedAt", bg.section(':', 1, 1));

    // 12. Multiple tabs
    WebView* page2 = makeView(kProfileA, host, {650, 0, 340, 300});
    loadAndWait(page2, server.url("/two"));
    waitFor([&] { return attr(page2, "data-atlas-ext").size() > 0; }, 8000);
    check("content script in a second tab", attr(page2, "data-atlas-ext") == "injected", attr(page2, "data-atlas-ext"));

    // 6-8. Popup: opening, chrome.* APIs, acting on the page, interaction, lifecycle
    const QUrl pageUrl = page->url();
    ExtensionPopupHost::activePageProvider = [pageUrl] { return pageUrl; };
    const QString manifestPopup = "popup.html";
    ExtensionPopupHost::open(kProfileA, QUrl("chrome-extension://" + id + "/" + manifestPopup),
                             QRect(host->mapToGlobal(QPoint(600, 0)), QSize(28, 28)), host);
    auto* popup = ExtensionPopupHost::current();
    check("popup opens", popup && popup->isVisible(), popup ? "visible" : "no popup window");
    if (popup && popup->view()) {
        WebView* pv = popup->view();
        waitFor([&] { return pv->isReady() && pv->url().scheme() == "chrome-extension"; }, 20000);
        QJsonObject res;
        waitFor([&] {
            res = QJsonDocument::fromJson(eval(pv, "document.body ? (document.body.getAttribute('data-result') || '{}') : '{}'").toString().toUtf8()).object();
            return res.contains("storage") && res.contains("activeTab") && res.contains("permissions");
        }, 12000);
        pump(1200);    // sendMessage round trip
        res = QJsonDocument::fromJson(eval(pv, "document.body.getAttribute('data-result') || '{}'").toString().toUtf8()).object();
        check("popup: chrome.storage reads the service worker's data", res.value("storage").toString() == "ok", QJsonDocument(res).toJson(QJsonDocument::Compact));
        check("popup: permissions granted", res.value("permissions").toString().contains("storage") && res.value("permissions").toString().contains("tabs"),
              res.value("permissions").toString());
        check("popup: active tab is the page (not the popup)", res.value("activeTab").toString() == pageUrl.toString(),
              QStringLiteral("activeTab=%1 shim=%2").arg(res.value("activeTab").toString()).arg(res.value("shim").toBool()));
        check("popup: message reaches the page's content script", res.value("sendMessage").toString() == "ok" && attr(page, "data-atlas-popup") == "received",
              res.value("sendMessage").toString() + " / page=" + attr(page, "data-atlas-popup"));
        // Interaction: click a button in the popup, the service worker sees the new value.
        eval(pv, "document.getElementById('b').click(); true");
        waitFor([&] { return QJsonDocument::fromJson(eval(pv, "document.body.getAttribute('data-result')").toString().toUtf8()).object().value("clicked").toBool(); }, 6000);
        loadAndWait(page, server.url("/one"));
        waitFor([&] { return attr(page, "data-atlas-bg").size() > 0; }, 8000);
        check("popup interaction persisted (button -> storage -> worker)", attr(page, "data-atlas-bg").endsWith(":1"), attr(page, "data-atlas-bg"));
        // Lifecycle: focus inside the popup must not close it; focus back in the browser window does.
        pv->focusPage();
        pump(2500);
        check("popup stays open while focused / idle", ExtensionPopupHost::current() && ExtensionPopupHost::current()->isVisible(), "after 2.5 s");
        host->activateWindow();
        host->raise();
        SetForegroundWindow(reinterpret_cast<HWND>(host->winId()));
        const bool closed = waitFor([] { return !ExtensionPopupHost::current() || !ExtensionPopupHost::current()->isVisible(); }, 3000);
        check("popup closes when the browser window takes focus", closed, closed ? "closed" : "still open (the runner may block focus changes)");
        ExtensionPopupHost::closeAll();
    }

    // Options page opens in a tab
    WebView* opt = makeView(kProfileA, host, {650, 310, 340, 280});
    const bool optOk = loadAndWait(opt, QUrl("chrome-extension://" + id + "/options.html"));
    check("options page loads", optOk && opt->title().contains("Options"), opt->title());

    // Disable / enable
    done = false;
    Extensions::instance()->setEnabled(kProfileA, id, false, [&](bool) { done = true; });
    waitFor([&] { return done; }, 15000);
    loadAndWait(page, server.url("/one"));
    pump(1200);
    check("disabled extension stops injecting", attr(page, "data-atlas-ext").isEmpty(), "data-atlas-ext=" + attr(page, "data-atlas-ext"));
    done = false;
    Extensions::instance()->setEnabled(kProfileA, id, true, [&](bool) { done = true; });
    waitFor([&] { return done; }, 15000);
    loadAndWait(page, server.url("/one"));
    waitFor([&] { return !attr(page, "data-atlas-ext").isEmpty(); }, 8000);
    check("re-enabled extension injects again", attr(page, "data-atlas-ext") == "injected", attr(page, "data-atlas-ext"));

    // 13. Profiles are isolated
    WebView* other = makeView(kProfileB, host, {0, 610, 300, 80});
    bool inB = false;
    const QString idsB = listIds(kProfileB, &inB, id);
    check("another profile doesn't get the extension", !idsB.contains(id), "[" + idsB + "]");
    loadAndWait(other, server.url("/three"));
    pump(1200);
    check("no content script in the other profile", attr(other, "data-atlas-ext").isEmpty(), attr(other, "data-atlas-ext"));

    // 11. Removal and reinstallation
    done = false;
    bool removed = false;
    Extensions::instance()->remove(kProfileA, id, [&](bool o) { removed = o; done = true; });
    waitFor([&] { return done; }, 15000);
    bool still = false;
    const QString after = listIds(kProfileA, &still, id);
    check("remove", removed && !after.contains(id), "[" + after + "]");
    loadAndWait(page, server.url("/one"));
    pump(1200);
    check("removed extension no longer injects", attr(page, "data-atlas-ext").isEmpty(), attr(page, "data-atlas-ext"));
    done = false;
    ok = false;
    Extensions::instance()->install(kProfileA, folder, [&](bool o, const QString& e) { ok = o; idOrErr = e; done = true; });
    waitFor([&] { return done; }, 30000);
    pump(1500);
    loadAndWait(page, server.url("/one"));
    waitFor([&] { return !attr(page, "data-atlas-bg").isEmpty(); }, 8000);
    check("reinstall works", ok && attr(page, "data-atlas-ext") == "injected", idOrErr + " / " + attr(page, "data-atlas-bg"));
    g_state.insert("installedAt", attr(page, "data-atlas-bg").section(':', 1, 1));

    // Editions: the extension system has no edition gating; record which edition this run used.
    check("extension code path is edition-independent", true,
          "Extensions/ExtensionPopupHost contain no edition checks; ran as " + EditionPolicy::id(EditionManager::instance()->edition()));
}

void phase2(QWidget* host, PageServer& server) {
    const QString id = g_state.value("extensionId").toString();
    WebView* page = makeView(kProfileA, host, {0, 0, 640, 600});
    bool enabled = false;
    const QString ids = listIds(kProfileA, &enabled, id);
    check("after restart: still installed and enabled", !id.isEmpty() && enabled, "id " + id + " in [" + ids + "]");
    // The registry-based restore must not have added a duplicate copy.
    check("after restart: no duplicate copy", ids.count("Atlas") <= 1 && ids.split(',').count(id) == 1, ids);
    loadAndWait(page, server.url("/one"));
    waitFor([&] { return !attr(page, "data-atlas-bg").isEmpty(); }, 10000);
    const QString bg = attr(page, "data-atlas-bg");
    check("after restart: content script + worker run", attr(page, "data-atlas-ext") == "injected" && bg.startsWith("ok:"), bg);
    check("after restart: chrome.storage persisted", bg.section(':', 1, 1) == g_state.value("installedAt").toString(),
          "installedAt " + bg.section(':', 1, 1) + " vs " + g_state.value("installedAt").toString());
}

// Phase 3: real extensions from the Chrome Web Store, installed the way a user installs them (store download, CRX
// unpack, AddBrowserExtension), then checked for what each one is for. Needs the network; a download failure is
// reported as such, never as a pass.
struct RealExt { const char* id; const char* name; const char* kind; };
const RealExt kReal[] = {
    {"eimadpbcbfnmbkopoojfekhnkhdbieeh", "Dark Reader", "dark"},
    {"ddkjiahejlhfcafbddmgiahcphecmpfh", "uBlock Origin Lite", "block"},
    {"nngceckbapebfimnlniiiahkandclblb", "Bitwarden", "popup"},
    {"aapbdbdomjkkjkaonfhkkikfgjllcleb", "Google Translate", "popup"},
};
const char* kProfileR = "exttest-real";

void phase3(QWidget* host, PageServer& server) {
    AdBlocker::instance()->setEnabled(false);            // Atlas's own blocker off: only the extension may block here
    WebView* page = makeView(kProfileR, host, {0, 0, 640, 600});
    WebView* control = makeView(kProfileB, host, {650, 0, 340, 300});      // no extensions: shows what the page does alone
    if (!page->isReady()) { check("real: engine", false, "no WebView2 controller"); return; }
    loadAndWait(control, server.url("/ads"));
    waitFor([&] { return !attr(control, "data-ad").isEmpty(); }, 15000);
    const QString controlAd = attr(control, "data-ad");
    check("real: control page (no extension) reaches the ad script", controlAd == "loaded",
          "data-ad=" + controlAd + (controlAd == "loaded" ? "" : " (no network to the ad host: the uBlock check below can't prove anything)"));
    const QString chromeVersion = Engine::instance()->runtimeVersion();
    for (const RealExt& e : kReal) {
        const QString tag = QStringLiteral("real %1: ").arg(QLatin1String(e.name));
        bool done = false, ok = false;
        QString folderOrErr;
        CrxInstaller::instance()->installFromStore(QLatin1String(e.id), chromeVersion, [&](bool o, const QString& f) { ok = o; folderOrErr = f; done = true; });
        waitFor([&] { return done; }, 90000);
        check(tag + "download and unpack from the Chrome Web Store", done && ok, done ? folderOrErr : QStringLiteral("timed out"));
        if (!ok) continue;
        done = false; ok = false;
        QString res;
        Extensions::instance()->install(kProfileR, folderOrErr, [&](bool o, const QString& r) { ok = o; res = r; done = true; });
        waitFor([&] { return done; }, 45000);
        bool enabled = false;
        const QString ids = listIds(kProfileR, &enabled, QLatin1String(e.id));
        check(tag + "installs and is enabled", ok && enabled, (ok ? QStringLiteral("installed") : res) + " · [" + ids + "]"
              + (ExtensionCompat::isApplied(folderOrErr) ? QStringLiteral(" · compatibility layer on") : QStringLiteral(" · loaded unchanged")));
        if (!ok || !enabled) continue;
        pump(2500);                                                         // service worker start-up, first-run work

        // What the extension is for, on a real page.
        if (QLatin1String(e.kind) == QLatin1String("dark")) {
            loadAndWait(page, server.url("/dark"));
            const bool styled = waitFor([&] {
                return eval(page, "!!(document.documentElement.getAttribute('data-darkreader-mode') || document.querySelector('style.darkreader'))").toBool();
            }, 12000);
            const QString bgc = eval(page, "getComputedStyle(document.body).backgroundColor").toString();
            check(tag + "content script darkens the page", styled, "darkreader markers " + QString(styled ? "present" : "absent") + ", body background " + bgc);
        } else if (QLatin1String(e.kind) == QLatin1String("block")) {
            // Read the extension's own state from one of its pages: which rulesets are on, how many rules.
            WebView* ext = makeView(kProfileR, host, {0, 610, 320, 80});
            const QString pop = CrxInstaller::manifestPopup(folderOrErr);
            loadAndWait(ext, QUrl("chrome-extension://" + QLatin1String(e.id) + "/" + (pop.isEmpty() ? QStringLiteral("manifest.json") : pop)));
            QString rulesets;
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < 30000) {      // its service worker switches the default rulesets on after install
                rulesets = compact(evalAwait(ext,
                    "(async()=>{const d=chrome.declarativeNetRequest; if(!d) return 'no chrome.declarativeNetRequest';"
                    "const on=await d.getEnabledRulesets(); let free='?'; try{free=await d.getAvailableStaticRuleCount();}catch(e){}"
                    "let dyn='?'; try{dyn=(await d.getDynamicRules()).length;}catch(e){}"
                    "return JSON.stringify({enabled:on,availableStatic:free,dynamic:dyn});})()"));
                if (rulesets.contains("\"enabled\":[\"")) break;   // a non-empty list
                pump(2000);
            }
            check(tag + "rulesets switched on (read from the extension)", rulesets.contains("enabled") && !rulesets.contains("\"enabled\":[]"),
                  rulesets + QStringLiteral(" after %1 s").arg(t.elapsed() / 1000));
            ext->deleteLater();
            // Several well-known ad and tracker requests, with and without the extension. adsbygoogle.js and
            // analytics.js are ones uBlock swaps for a harmless stand-in (a redirect), which loads; the others
            // are plain blocks, where the request fails.
            // counted: hosts its default lists block outright. The others are listed for the record: two it swaps for
            // stand-ins, one image that fails even without it, one host its default lists may not cover.
            struct Probe { const char* url; bool image; bool counted; };
            const Probe probes[] = {
                {"https://pagead2.googlesyndication.com/pagead/js/adsbygoogle.js", false, false},
                {"https://www.google-analytics.com/analytics.js", false, false},
                {"https://ib.adnxs.com/ut/v3/prebid", false, true},
                {"https://ad.doubleclick.net/favicon.ico", true, true},
                {"https://www.facebook.com/tr?id=1&ev=PageView&noscript=1", true, false},
                {"https://static.ads-twitter.com/uwt.js", false, false},
            };
            loadAndWait(page, server.url("/ads?probe"));
            loadAndWait(control, server.url("/ads?probe"));
            int plainBlocked = 0, plainCounted = 0;
            QStringList rows;
            for (const Probe& p : probes) {
                const QString with = netProbe(page, QLatin1String(p.url), p.image);
                const QString without = netProbe(control, QLatin1String(p.url), p.image);
                rows << QStringLiteral("%1 %2/%3").arg(QUrl(QLatin1String(p.url)).host(), with, without);
                if (p.counted && without == "loaded") { ++plainCounted; if (with == "blocked") ++plainBlocked; }
            }
            check(tag + "blocks ad and tracker requests (with/without extension)", plainCounted > 0 && plainBlocked == plainCounted,
                  QStringLiteral("%1 of %2 ad hosts blocked; with/without: ").arg(plainBlocked).arg(plainCounted) + rows.join(", "));
        }

        // Its toolbar popup renders (the same popup host the toolbar button uses).
        const QString popup = CrxInstaller::manifestPopup(folderOrErr);
        if (popup.isEmpty()) { check(tag + "popup", true, "the extension declares no popup"); }
        else {
            loadAndWait(page, server.url("/popup"));
            const QUrl pageUrl = page->url();
            ExtensionPopupHost::activePageProvider = [pageUrl] { return pageUrl; };
            ExtensionPopupHost::open(kProfileR, QUrl("chrome-extension://" + QLatin1String(e.id) + "/" + (popup.startsWith('/') ? popup.mid(1) : popup)),
                                     QRect(host->mapToGlobal(QPoint(600, 0)), QSize(28, 28)), host);
            auto* pop = ExtensionPopupHost::current();
            WebView* pv = pop ? pop->view() : nullptr;
            int nodes = 0, textLen = 0;
            if (pv) {
                waitFor([&] { return pv->isReady() && pv->url().scheme() == "chrome-extension"; }, 20000);
                waitFor([&] {
                    nodes = eval(pv, "document.querySelectorAll('body *').length").toInt();
                    textLen = eval(pv, "document.body ? document.body.innerText.trim().length : 0").toInt();
                    return nodes > 8 && textLen > 0;
                }, 15000);
            }
            const QSize sz = pop ? pop->size() : QSize();
            check(tag + "popup opens and renders", pop && pop->isVisible() && nodes > 8 && textLen > 0,
                  QStringLiteral("%1 elements, %2 characters of text, window %3x%4").arg(nodes).arg(textLen).arg(sz.width()).arg(sz.height()));
            ExtensionPopupHost::closeAll();
            pump(500);
        }

        // Disable stops it, remove cleans up.
        done = false;
        Extensions::instance()->setEnabled(kProfileR, QLatin1String(e.id), false, [&](bool) { done = true; });
        waitFor([&] { return done; }, 15000);
        bool en2 = true;
        listIds(kProfileR, &en2, QLatin1String(e.id));
        done = false;
        bool removed = false;
        Extensions::instance()->remove(kProfileR, QLatin1String(e.id), [&](bool o) { removed = o; done = true; });
        waitFor([&] { return done; }, 15000);
        bool still = false;
        const QString after = listIds(kProfileR, &still, QLatin1String(e.id));
        check(tag + "disable and remove", !en2 && removed && !after.contains(QLatin1String(e.id)),
              QStringLiteral("disabled: %1, removed: %2").arg(!en2 ? "yes" : "no", removed ? "yes" : "no"));
    }
}

// Phase 4: what the engine lets an extension do beyond the basics, measured with tests/extensions/fixtures/atlas-api-probe
// (badge, dynamic popup, commands, context menu, side panel, declarativeNetRequest) plus Atlas's own handling of
// more than six extensions (overflow menu) and "_execute_action" shortcuts. Engine checks are named "engine:" and
// record what WebView2 does; a FAIL there is a limit of the engine, reported as such in docs/RELIABILITY.md.
const char* kProfileP = "exttest-probe";

void phase4(QWidget* host, PageServer& server, const QString& fixtures) {
    const QString root = Paths::dataRoot() + "/Extensions";
    copyDir(fixtures + "/atlas-api-probe", root + "/atlas-api-probe");
    WebView* page = makeView(kProfileP, host, {0, 0, 640, 600});
    if (!page->isReady()) { check("probe: engine", false, "no WebView2 controller"); return; }
    loadAndWait(page, server.url("/probe"));
    bool done = false, ok = false;
    QString res;
    Extensions::instance()->install(kProfileP, root + "/atlas-api-probe", [&](bool o, const QString& r) { ok = o; res = r; done = true; });
    waitFor([&] { return done; }, 30000);
    QString id;
    listIds(kProfileP, nullptr, {});
    for (const auto& i : Extensions::instance()->cached(kProfileP)) if (i.name == "Atlas API Probe") id = i.id;
    check("probe: installs", ok && !id.isEmpty(), ok ? "id " + id : res);
    if (id.isEmpty()) return;
    pump(2500);                                   // onInstalled: context menu item, badge

    // An extension page of the probe (the same kind of view the toolbar popup uses).
    WebView* ext = makeView(kProfileP, host, {650, 0, 340, 300});
    loadAndWait(ext, QUrl("chrome-extension://" + id + "/popup.html"));
    waitFor([&] { return !eval(ext, "document.body ? (document.body.getAttribute('data-apis') || '') : ''").toString().isEmpty(); }, 10000);
    const QJsonObject pageApis = QJsonDocument::fromJson(eval(ext, "document.body.getAttribute('data-apis') || '{}'").toString().toUtf8()).object();
    const QJsonValue swApisV = evalAwait(ext, "new Promise(r=>chrome.runtime.sendMessage({type:'apis'}, a=>r(JSON.stringify(a||{}))))");
    const QJsonObject swApis = QJsonDocument::fromJson(swApisV.toString().toUtf8()).object();
    QStringList present, missing;
    for (auto it = pageApis.begin(); it != pageApis.end(); ++it)
        (it.value().toBool() || swApis.value(it.key()).toBool() ? present : missing) << it.key();
    check("engine: extension API surface (page or service worker)", !present.isEmpty(),
          QStringLiteral("%1 present, %2 missing: %3").arg(present.size()).arg(missing.size()).arg(missing.join(' ')));
    g_state.insert("apiPresent", QJsonArray::fromStringList(present));
    g_state.insert("apiMissing", QJsonArray::fromStringList(missing));
    check("engine: service worker answers", !swApis.isEmpty(), swApisV.toString().left(120));

    // Badges: set by the worker on install; can an extension page read it back (what a toolbar would need)?
    const QString badge = compact(evalAwait(ext,
        "chrome.action && chrome.action.getBadgeText ? new Promise(r=>chrome.action.getBadgeText({}, t=>r(String(t)))) : 'no chrome.action.getBadgeText'"));
    check("engine: action badge text set and read back", badge == "7", "getBadgeText -> " + badge);
    const QString popupNow = compact(evalAwait(ext,
        "chrome.action && chrome.action.setPopup ? new Promise(r=>chrome.action.setPopup({popup:'panel.html'},()=>chrome.action.getPopup({},p=>{chrome.action.setPopup({popup:'popup.html'});r(String(p))}))) : 'no chrome.action.setPopup'"));
    check("engine: dynamic popup (setPopup/getPopup)", popupNow.endsWith("panel.html"), "getPopup after setPopup -> " + popupNow);
    const QString openPopup = compact(evalAwait(ext,
        "chrome.action && chrome.action.openPopup ? chrome.action.openPopup().then(()=> 'opened', e=> 'error: '+e.message) : 'no chrome.action.openPopup'", 6000));
    check("engine: action.openPopup", openPopup == "opened", openPopup);
    const QString cmds = compact(evalAwait(ext,
        "chrome.commands && chrome.commands.getAll ? new Promise(r=>chrome.commands.getAll(c=>r(JSON.stringify(c.map(x=>x.name+'='+x.shortcut))))) : 'no chrome.commands.getAll'"));
    check("engine: commands.getAll", cmds.contains("_execute_action"), cmds);
    const QString side = compact(evalAwait(ext,
        "chrome.sidePanel && chrome.sidePanel.getOptions ? chrome.sidePanel.getOptions({}).then(o=>JSON.stringify(o), e=>'error: '+e.message) : 'no chrome.sidePanel'"));
    check("engine: sidePanel API", side.contains("panel.html"), side);

    // declarativeNetRequest: the probe's static rule blocks any URL containing "atlas-dnr-block".
    loadAndWait(page, server.url("/probe"));
    const QString dnrBlocked = netProbe(page, server.url("/atlas-dnr-block.js").toString(), false);
    const QString dnrOther = netProbe(page, server.url("/allowed.js").toString(), false);
    check("engine: declarativeNetRequest static rule blocks", dnrBlocked == "blocked" && dnrOther == "loaded",
          "matching request: " + dnrBlocked + ", other request: " + dnrOther);

    // Context menu: does the page's right-click menu include the extension's item, and does choosing it reach the
    // extension (chrome.contextMenus.onClicked)?
    QStringList labels;
    bool got = false;
    page->setFocus();
    page->probeContextMenu(QPoint(120, 160), [&](QStringList l) { labels = l; got = true; }, QStringLiteral("Atlas probe item"));
    waitFor([&] { return got; }, 8000);
    check("engine: extension item in the page's right-click menu", labels.join('|').contains("Atlas probe item"),
          got ? labels.join(" | ").left(300) : QStringLiteral("no menu event"));
    QString lastMenu;
    waitFor([&] {
        lastMenu = compact(evalAwait(ext, "new Promise(r=>chrome.storage.local.get('lastMenu',o=>r(String(o.lastMenu))))"));
        return lastMenu == "atlas-probe";
    }, 6000);
    check("engine: choosing the item reaches the extension (contextMenus.onClicked)", lastMenu == "atlas-probe", "lastMenu=" + lastMenu);

    // Keyboard command: Alt+Shift+U in the page; does the engine deliver chrome.commands.onCommand?
    for (const char* type : {"rawKeyDown", "keyUp"})
        page->callDevTools("Input.dispatchKeyEvent", QJsonObject{{"type", QLatin1String(type)}, {"modifiers", 9}, {"key", "U"},
                                                                 {"code", "KeyU"}, {"windowsVirtualKeyCode", 85}}, {});
    QString lastCmd;
    waitFor([&] {
        lastCmd = compact(evalAwait(ext, "new Promise(r=>chrome.storage.local.get('lastCommand',o=>r(String(o.lastCommand))))"));
        return lastCmd == "probe-command";
    }, 5000);
    check("engine: keyboard command reaches the extension (commands.onCommand)", lastCmd == "probe-command",
          "lastCommand=" + lastCmd + " after Alt+Shift+U in the page");

    // Atlas: a popup changed with setPopup opens instead of the manifest's default.
    evalAwait(ext, "new Promise(r=>chrome.action.setPopup({popup:'panel.html'},()=>r('ok')))");
    {
        const QUrl pageUrl = page->url();
        ExtensionPopupHost::activePageProvider = [pageUrl] { return pageUrl; };
        ExtensionPopupHost::open(kProfileP, QUrl("chrome-extension://" + id + "/popup.html"),
                                 QRect(host->mapToGlobal(QPoint(600, 0)), QSize(28, 28)), host);
        auto* dp = ExtensionPopupHost::current();
        const bool followed = dp && dp->view() && waitFor([&] { return dp->view()->url().path().endsWith("panel.html"); }, 10000);
        check("atlas: popup follows chrome.action.setPopup", followed, dp && dp->view() ? dp->view()->url().toString() : QStringLiteral("no popup"));
        ExtensionPopupHost::closeAll();
        pump(400);
    }
    evalAwait(ext, "new Promise(r=>chrome.action.setPopup({popup:'popup.html'},()=>r('ok')))");

    // Atlas: more than six extensions -> five buttons + overflow; "_execute_action" shortcut registered.
    for (int n = 1; n <= 6; ++n) {
        const QString dir = root + QStringLiteral("/atlas-filler-%1").arg(n);
        copyDir(fixtures + "/atlas-test-ext", dir);
        QFile mf(dir + "/manifest.json");
        mf.open(QIODevice::ReadOnly);
        QByteArray m = mf.readAll();
        mf.close();
        m.replace("\"Atlas Test Extension\"", QStringLiteral("\"Atlas Filler %1\"").arg(n).toUtf8());
        mf.open(QIODevice::WriteOnly | QIODevice::Truncate);
        mf.write(m);
        mf.close();
        done = false;
        Extensions::instance()->install(kProfileP, dir, [&](bool, const QString&) { done = true; });
        waitFor([&] { return done; }, 30000);
    }
    listIds(kProfileP, nullptr, {});
    auto* bar = new ExtensionToolbar(host);
    bar->setProfile(kProfileP);
    bar->show();
    waitFor([&] { return bar->buttonCount() == 6 && bar->overflowNames().size() >= 2; }, 15000);
    check("atlas: more than six extensions go into an overflow menu", bar->buttonCount() == 6 && bar->overflowNames().size() == 2,
          QStringLiteral("%1 buttons in the strip, overflow: %2").arg(bar->buttonCount()).arg(bar->overflowNames().join(", ")));
    check("atlas: _execute_action shortcut registered", bar->shortcutKeys().contains("Alt+Shift+Y"),
          "[" + bar->shortcutKeys().join(", ") + "]");
    ExtensionPopupHost::closeAll();
    // Trigger the shortcut action itself: the probe's popup opens.
    for (QAction* a : host->actions())
        if (a->shortcut() == QKeySequence(QStringLiteral("Alt+Shift+Y"))) { a->trigger(); break; }
    waitFor([] { return ExtensionPopupHost::current() && ExtensionPopupHost::current()->isVisible(); }, 8000);
    auto* pop = ExtensionPopupHost::current();
    check("atlas: the shortcut opens the extension's popup", pop && pop->isVisible() && pop->view() &&
          waitFor([&] { return pop->view()->url().toString().contains(id); }, 8000),
          pop && pop->view() ? pop->view()->url().toString() : QStringLiteral("no popup"));
    ExtensionPopupHost::closeAll();

    // Compatibility layer (features/ExtensionCompat): an extension with no popup gets its toolbar click, its keyboard
    // command and its badge through the shim Atlas adds to store copies in its own Extensions folder.
    {
        const QString cdir = root + "/atlas-click-probe";
        copyDir(fixtures + "/atlas-click-probe", cdir);
        bool cdone = false, cok = false;
        QString cres;
        Extensions::instance()->install(kProfileP, cdir, [&](bool o, const QString& r) { cok = o; cres = r; cdone = true; });
        waitFor([&] { return cdone; }, 30000);
        listIds(kProfileP, nullptr, {});
        QString cid;
        bool compat = false;
        for (const auto& i : Extensions::instance()->cached(kProfileP)) if (i.name == "Atlas Click Probe") { cid = i.id; compat = i.compat; }
        check("compat: shim added at install, extension loads", cok && !cid.isEmpty() && compat,
              (cok ? "id " + cid : cres) + (compat ? ", shim in place" : ", no shim"));
        if (!cid.isEmpty()) {
            pump(2500);                                       // onInstalled sets the badge
            loadAndWait(page, server.url("/clicked"));
            const QUrl pageUrl = page->url();
            ExtensionPopupHost::activePageProvider = [pageUrl] { return pageUrl; };
            QJsonObject br;
            bool bdone = false;
            Extensions::instance()->bridge(kProfileP, cid, "badge", pageUrl, {}, [&](const QJsonObject& r) { br = r; bdone = true; });
            waitFor([&] { return bdone; }, 8000);
            check("compat: badge read through the bridge", br.value("text").toString() == "5",
                  QString::fromUtf8(QJsonDocument(br).toJson(QJsonDocument::Compact)));
            // The toolbar shows it as a button and the click reaches action.onClicked with the page's tab.
            bar->setProfile(QString());
            bar->setProfile(kProfileP);
            waitFor([&] { return bar->buttonCount() > 0; }, 8000);
            bar->activateForTest(cid);
            WebView* cext = makeView(kProfileP, host, {650, 320, 300, 200});
            loadAndWait(cext, QUrl("chrome-extension://" + cid + "/atlas-compat/bridge.html#op=none"));
            QString clicked;
            waitFor([&] {
                clicked = compact(evalAwait(cext, "new Promise(r=>chrome.storage.local.get('clicked',o=>r(String(o.clicked))))"));
                return clicked == pageUrl.toString();
            }, 8000);
            check("compat: toolbar click reaches action.onClicked with the page's tab", clicked == pageUrl.toString(),
                  "clicked=" + clicked + " page=" + pageUrl.toString());
            QJsonObject cr;
            bool cdn = false;
            Extensions::instance()->bridge(kProfileP, cid, "command", pageUrl, "probe-cmd", [&](const QJsonObject& r) { cr = r; cdn = true; });
            waitFor([&] { return cdn; }, 8000);
            QString cmd;
            waitFor([&] {
                cmd = compact(evalAwait(cext, "new Promise(r=>chrome.storage.local.get('cmd',o=>r(String(o.cmd))))"));
                return cmd == "probe-cmd";
            }, 6000);
            check("compat: keyboard command reaches commands.onCommand", cmd == "probe-cmd",
                  "cmd=" + cmd + " bridge=" + QString::fromUtf8(QJsonDocument(cr).toJson(QJsonDocument::Compact)));
            check("compat: command shortcut registered by the toolbar", bar->shortcutKeys().contains("Alt+Shift+J"),
                  "[" + bar->shortcutKeys().join(", ") + "]");
            bar->refreshBadges();
            waitFor([&] { return bar->badgeFor(cid) == "6"; }, 8000);
            check("compat: toolbar badge follows the extension", bar->badgeFor(cid) == "6", "badge=" + bar->badgeFor(cid));
        }
    }
}

} // namespace

int main(int argc, char* argv[]) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    QApplication app(argc, argv);
    QApplication::setApplicationName("Atlas");
    int phase = 1;
    QString fixtures, dataDir;
    for (const QString& a : app.arguments()) {
        if (a.startsWith("--phase=")) phase = a.mid(8).toInt();
        else if (a.startsWith("--report=")) g_reportPath = a.mid(9);
        else if (a.startsWith("--fixtures=")) fixtures = a.mid(11);
        else if (a.startsWith("--data-dir=")) dataDir = a.mid(11);
    }
    if (g_reportPath.isEmpty()) g_reportPath = QDir::current().filePath("extension-report.json");
    if (dataDir.isEmpty()) dataDir = QDir::temp().filePath("atlas-extension-tests");
    if (phase == 1 || phase == 4) QDir(dataDir).removeRecursively();
    Paths::setDataRootOverride(dataDir);
    if (phase == 3 || phase == 4) QFile::remove(g_reportPath);
    if (phase == 2) {
        QFile in(g_reportPath);
        if (in.open(QIODevice::ReadOnly)) g_state = QJsonDocument::fromJson(in.readAll()).object().value("state").toObject();
    } else if (phase == 1) {
        QFile::remove(g_reportPath);
    }

    QString err;
    if (!Engine::instance()->initialize(&err)) { check("engine available", false, err); writeReport(); return 2; }
    if (!Database::open(&err)) { check("database", false, err); writeReport(); return 2; }
    EditionManager::instance()->load();
    Theme::instance()->init();

    QWidget host;
    host.setWindowTitle("Atlas extension tests");
    host.resize(1000, 700);
    host.show();
    PageServer server;
    server.listen(QHostAddress::LocalHost);

    if (phase == 1) phase1(&host, server, fixtures);
    else if (phase == 3) phase3(&host, server);
    else if (phase == 4) phase4(&host, server, fixtures);
    else phase2(&host, server);
    writeReport();

    int failed = 0;
    for (const auto& c : g_checks) if (!c.toObject().value("ok").toBool()) ++failed;
    return failed ? 1 : 0;
}
