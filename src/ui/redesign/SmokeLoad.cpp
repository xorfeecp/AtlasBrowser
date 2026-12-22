// Everyday speed, measured inside the real app, split into Atlas's share and the engine's share:
//   - New Tab: how long Atlas takes to show it (the call itself, then its first paint).
//   - Opening real sites: from Atlas's call to the engine starting the navigation (Atlas: the page view and its
//     controller), then the page's own Navigation Timing (engine: network, first contentful paint, load). WebView2 is
//     Edge's engine, so the second part is what Edge itself would take for the same page on the same machine.
//   - Scrolling: 150 frames of scrolling driven inside the page; frame intervals from requestAnimationFrame.
//   - Many tabs: memory (Atlas and engine) with a dozen pages open, and the UI-thread cost of switching among them.
// Video and GPU smoothness need a real GPU, which the CI runner doesn't have; Record performance covers those on a PC.
#include "ui/MainWindow.h"
#include "core/WebView.h"
#include "core/ComUtil.h"
#include "perf/AdaptivePerformance.h"
#include "ui/BrowserTab.h"
#include "app/UpdateManager.h"
#include "app/Edition.h"
#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QVersionNumber>
#include <algorithm>
#include <memory>

namespace sb {

namespace {
void settle(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
}

// Runs a script and waits (pumping events) for its JSON answer; empty object on timeout.
QJsonObject evalJson(WebView* v, const QString& js, int timeoutMs = 4000) {
    if (!v) return {};
    bool done = false;
    QJsonObject out;
    QPointer<WebView> pv(v);
    v->executeScript(js, [&done, &out](const QString& json) {
        const QJsonValue val = com::decodeScriptResult(json);
        out = QJsonDocument::fromJson(val.toString().toUtf8()).object();
        done = true;
    });
    QElapsedTimer t;
    t.start();
    while (!done && t.elapsed() < timeoutMs && pv) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return out;
}

// Polls a value the page stores on window until it is there.
QJsonObject waitJson(WebView* v, const QString& expr, int timeoutMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < timeoutMs) {
        const QJsonObject o = evalJson(v, QStringLiteral("JSON.stringify(%1||null)").arg(expr), 2000);
        if (!o.isEmpty()) return o;
        settle(150);
    }
    return {};
}

QString ms(double v) { return QString::number(v, 'f', v < 10 ? 1 : 0) + QStringLiteral(" ms"); }
} // namespace

void MainWindow::smokeLoad(SmokeCheck check, std::function<void()> done) {
    showNormal();
    resize(1400, 880);
    settle(300);

    // ---- Updates: the newest published release is never older than this build, so nothing is offered or staged.
    if (m_updates) {
        QString result;
        auto c1 = connect(m_updates, &UpdateManager::upToDate, this, [&result](bool) { result = QStringLiteral("up to date"); });
        auto c2 = connect(m_updates, &UpdateManager::checkFailed, this, [&result](const QString& e, bool) { result = QStringLiteral("check failed: ") + e; });
        auto c3 = connect(m_updates, &UpdateManager::updateAvailable, this, [this, &result] {
            result = QStringLiteral("offers %1").arg(m_updates->info().versionNumber);
        });
        m_updates->checkNow(false);
        QElapsedTimer t;
        t.start();
        while (result.isEmpty() && t.elapsed() < 20000) settle(50);
        disconnect(c1); disconnect(c2); disconnect(c3);
        bool ok = true;
        if (result.startsWith(QLatin1String("offers")))
            ok = QVersionNumber::fromString(m_updates->info().versionNumber) > QVersionNumber::fromString(QCoreApplication::applicationVersion());
        check("updates: never offers this build or an older one", ok,
              QStringLiteral("this build %1; %2").arg(QCoreApplication::applicationVersion(), result.isEmpty() ? QStringLiteral("no answer in 20 s") : result));
    }

    // ---- New Tab: the call, then until it has painted.
    {
        QList<double> calls, paints;
        for (int i = 0; i < 5; ++i) {
            QElapsedTimer t;
            t.start();
            BrowserTab* tab = newTab();
            const double call = t.nsecsElapsed() / 1e6;
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            if (tab) tab->repaint();
            calls << call;
            paints << t.nsecsElapsed() / 1e6;
            settle(120);
        }
        std::sort(calls.begin(), calls.end());
        std::sort(paints.begin(), paints.end());
        check("speed: open a New Tab", true,
              QStringLiteral("median %1 to create, %2 to its first paint (5 tries; worst %3)")
                  .arg(ms(calls[2]), ms(paints[2]), ms(paints.last())));
    }

    // ---- Real sites: Atlas's share, then the engine's. Each site is loaded once to warm the cache, then twice with
    // 0.4's request watching (every request waits on Atlas) and twice with 0.5's (only the big ad networks),
    // alternating, so the comparison isn't a cache effect.
    const QList<QUrl> sites{QUrl("https://en.wikipedia.org/wiki/Web_browser"), QUrl("https://www.bbc.com/news"),
                            QUrl("https://www.youtube.com/")};
    // The comparison costs a minute and a half: Balanced at 100% only (the other runs open each site once).
    const bool ab = EditionManager::instance()->is(Edition::Balanced) && qEnvironmentVariableIsEmpty("QT_SCALE_FACTOR");
    struct Load { bool ok = false; double atlas = 0, fcp = -1, load = 0, call = 0; };
    auto loadOnce = [this](const QUrl& u, int mode, QList<QPointer<BrowserTab>>* keep) {
        Load L;
        WebView::s_filterModeOverride = mode;
        const qint64 t0 = QDateTime::currentMSecsSinceEpoch();
        QElapsedTimer call;
        call.start();
        BrowserTab* tab = newTab(u, true);
        L.call = call.nsecsElapsed() / 1e6;
        WebView* v = nullptr;
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 20000 && tab && !(v = tab->view())) settle(10);
        const QJsonObject nav = waitJson(v, QStringLiteral(
            "(function(){var n=performance.getEntriesByType('navigation')[0];if(!n||!n.loadEventEnd)return null;"
            "var p=performance.getEntriesByType('paint').filter(function(e){return e.name=='first-contentful-paint'})[0];"
            "return {origin:performance.timeOrigin,load:n.loadEventEnd,fcp:p?p.startTime:-1};})()"), 20000);
        if (!nav.isEmpty()) {
            L.ok = true;
            L.atlas = nav.value("origin").toDouble() - t0;
            L.fcp = nav.value("fcp").toDouble();
            L.load = nav.value("load").toDouble();
        }
        if (keep) *keep << tab; else if (tab) closeTab(tab);
        settle(200);
        return L;
    };
    auto median = [](QList<double> v) { if (v.isEmpty()) return -1.0; std::sort(v.begin(), v.end()); return v[v.size() / 2]; };
    QList<QPointer<BrowserTab>> opened;
    const bool pool = WebView::s_poolEnabled;
    WebView::s_poolEnabled = false;                    // every load builds its own view, with the mode under test
    for (const QUrl& u : sites) {                     // real sites, once each (the runner's network varies a lot)
        const Load L = loadOnce(u, -1, nullptr);
        check(QStringLiteral("speed: open %1").arg(u.host()), true,
              L.ok && L.fcp >= 0 ? QStringLiteral("Atlas's part %1; engine: first paint %2, loaded %3").arg(ms(L.atlas), ms(L.fcp), ms(L.load))
                                 : QStringLiteral("no real page on the test machine's network (consent or error page)"));
    }
    // Request watching, 0.4 vs 0.5, on a page served from this machine (no network noise): 300 images from a local
    // server, so the difference is only what each request costs on its way through Atlas.
    if (ab) {
        auto* server = new QTcpServer(this);
        server->listen(QHostAddress::LocalHost);
        static const QByteArray png = QByteArray::fromBase64(
            "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==");
        connect(server, &QTcpServer::newConnection, server, [server] {
            while (QTcpSocket* c = server->nextPendingConnection()) {
                connect(c, &QTcpSocket::readyRead, c, [c] {
                    const QByteArray req = c->readAll();
                    const QByteArray path = req.split(' ').value(1);
                    QByteArray body, type = "image/png";
                    if (path.startsWith("/page")) {
                        type = "text/html";
                        body = "<!doctype html><title>Atlas request test</title><body>";
                        for (int i = 0; i < 300; ++i) body += "<img width=8 height=8 src='/i/" + path.mid(5) + "-" + QByteArray::number(i) + ".png'>";
                    } else body = png;
                    c->write("HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\nCache-Control: no-store\r\nContent-Length: "
                             + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
                    c->disconnectFromHost();
                });
                connect(c, &QTcpSocket::disconnected, c, &QObject::deleteLater);
            }
        });
        // Twice: with Atlas's UI thread idle, and with it busy 10 ms of every 16 (what painting an animation, typing
        // or a sidebar drag costs it), since a watched request waits for that thread to answer.
        for (const bool busy : {false, true}) {
            QTimer load;
            load.setTimerType(Qt::PreciseTimer);
            load.setInterval(16);
            connect(&load, &QTimer::timeout, this, [] { QElapsedTimer t; t.start(); while (t.elapsed() < 10) {} });
            if (busy) load.start();
            QList<double> oldLoad, newLoad;
            for (int round = 0; round < 6; ++round) {
                const int mode = ((round + 1) / 2) % 2 == 0 ? 2 : 1;     // 2,1,1,2,2,1: neither goes first every time
                const QUrl u(QStringLiteral("http://127.0.0.1:%1/page%2%3").arg(server->serverPort()).arg(busy ? "b" : "i").arg(round));
                const Load L = loadOnce(u, mode, nullptr);
                if (L.ok) (mode == 2 ? oldLoad : newLoad) << L.load;
            }
            load.stop();
            check(QStringLiteral("speed: 300 requests, UI thread %1: each watched by Atlas (0.4) vs only ad networks (0.5)")
                      .arg(busy ? QStringLiteral("busy") : QStringLiteral("idle")),
                  !oldLoad.isEmpty() && !newLoad.isEmpty(),
                  QStringLiteral("page with 300 images from this machine: 0.4 loaded in %1, 0.5 in %2 (median of 3 each)")
                      .arg(ms(median(oldLoad)), ms(median(newLoad))));
        }
        server->close();
        server->deleteLater();
    }
    WebView::s_filterModeOverride = -1;
    WebView::s_poolEnabled = pool;
    opened << newTab(sites.first(), true);             // the page the scroll test uses
    {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 20000 && opened.first() && !(opened.first()->view() && !waitJson(opened.first()->view(),
               QStringLiteral("(document.readyState=='complete'?{ok:1}:null)"), 1000).isEmpty())) settle(100);
    }

    // ---- Scrolling inside the page (Wikipedia: long text and images), 150 frames.
    if (!opened.isEmpty() && opened.first()) {
        BrowserTab* wiki = opened.first();
        activateTab(wiki);
        settle(600);
        WebView* v = wiki->view();
        evalJson(v, QStringLiteral(
            "(function(){window.__atlasScroll=null;var d=[],last=0,n=0;window.scrollTo(0,0);"
            "function f(ts){if(last)d.push(ts-last);last=ts;window.scrollBy(0,14);if(++n<150)requestAnimationFrame(f);"
            "else{d.sort(function(a,b){return a-b});var late=d.filter(function(x){return x>25}).length;"
            "window.__atlasScroll={p50:d[d.length>>1],p95:d[Math.floor(d.length*0.95)],worst:d[d.length-1],late:late,n:d.length,"
            "y:window.scrollY};}}requestAnimationFrame(f);return JSON.stringify({started:true});})()"));
        const QJsonObject sc = waitJson(v, QStringLiteral("window.__atlasScroll"), 15000);
        check("speed: scrolling a long page (in the page, 150 frames)", !sc.isEmpty(),
              sc.isEmpty() ? QStringLiteral("no result")
                           : QStringLiteral("frame p50 %1, p95 %2, worst %3; %4 of %5 frames over 25 ms; scrolled to %6 px")
                                 .arg(ms(sc.value("p50").toDouble()), ms(sc.value("p95").toDouble()), ms(sc.value("worst").toDouble()))
                                 .arg(sc.value("late").toInt()).arg(sc.value("n").toInt()).arg(sc.value("y").toInt()));
    }

    // ---- Many tabs: a dozen pages, memory and the cost of switching among them.
    {
        for (int i = 0; opened.size() < 12 && i < 8; ++i) opened << newTab(sites.at(i % sites.size()), false);
        settle(6000);
        AdaptivePerformance::instance()->sampleNow();
        const auto s = AdaptivePerformance::instance()->last();
        QList<double> sw;
        QList<BrowserTab*> live;
        for (const auto& p : opened) if (p) live << p.data();
        for (int i = 0; i < 12 && !live.isEmpty(); ++i) {
            QElapsedTimer t;
            t.start();
            activateTab(live.at(i % live.size()));
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            sw << t.nsecsElapsed() / 1e6;
            settle(150);
        }
        std::sort(sw.begin(), sw.end());
        check("speed: a dozen real pages open", s.atlasMb > 0,
              QStringLiteral("%1 tabs (%2 awake): Atlas %3 MB, engine %4 MB; switching between them: median %5, worst %6 of UI work")
                  .arg(s.openTabs).arg(s.awakeTabs).arg(s.atlasMb).arg(s.engineMb)
                  .arg(sw.isEmpty() ? QStringLiteral("?") : ms(sw[sw.size() / 2]), sw.isEmpty() ? QStringLiteral("?") : ms(sw.last())));
        for (const auto& p : opened) if (p) closeTab(p.data());
        settle(500);
    }
    QTimer::singleShot(0, this, [done] { done(); });
}

} // namespace sb
