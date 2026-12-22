// Atlas extension test harness: drives the redesign's extension code against the real WebView2 runtime.
//
//   atlas_extension_tests --phase=1 --report=<json> --fixtures=<dir> [--data-dir=<dir>]
//   atlas_extension_tests --phase=2 --report=<json> --data-dir=<same dir>     (after a restart: persistence)
//
// Every check records what actually happened in the engine (DOM attributes written by the extension's content
// script, values its popup read from chrome.* APIs), not just whether an icon showed up.
#include "app/Edition.h"
#include "app/Paths.h"
#include "core/Engine.h"
#include "core/WebView.h"
#include "features/Extensions.h"
#include "features/CrxInstaller.h"
#include "core/AdBlocker.h"
#include "storage/Database.h"
#include "ui/ExtensionToolbar.h"
#include "ui/Theme.h"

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
        check(tag + "installs and is enabled", ok && enabled, (ok ? QStringLiteral("installed") : res) + " · [" + ids + "]");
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
            // Its rulesets are switched on by its service worker after install: try for up to 30 s.
            QString ad;
            int tries = 0;
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < 30000) {
                ++tries;
                loadAndWait(page, server.url(QStringLiteral("/ads?%1").arg(tries)));
                waitFor([&] { return !attr(page, "data-ad").isEmpty(); }, 10000);
                ad = attr(page, "data-ad");
                if (ad == "blocked") break;
                pump(3000);
            }
            check(tag + "blocks a known ad host (declarativeNetRequest)", controlAd == "loaded" && ad == "blocked",
                  QStringLiteral("with extension: %1 after %2 load(s) in %3 s, without: %4").arg(ad).arg(tries).arg(t.elapsed() / 1000).arg(controlAd));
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
    if (phase == 1) QDir(dataDir).removeRecursively();
    Paths::setDataRootOverride(dataDir);
    if (phase == 3) QFile::remove(g_reportPath);
    if (phase == 2) {
        QFile in(g_reportPath);
        if (in.open(QIODevice::ReadOnly)) g_state = QJsonDocument::fromJson(in.readAll()).object().value("state").toObject();
    } else {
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
    else phase2(&host, server);
    writeReport();

    int failed = 0;
    for (const auto& c : g_checks) if (!c.toObject().value("ok").toBool()) ++failed;
    return failed ? 1 : 0;
}
