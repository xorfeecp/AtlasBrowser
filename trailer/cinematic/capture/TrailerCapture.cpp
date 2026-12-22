// Photographs the real Atlas interface for the launch trailer. Compiled into a throw-away CI build only (see
// apply_patch.py): it opens demo pages in the real AtlasBrowser-Redesign.exe, drives real commands and saves each real
// widget as a high-resolution PNG (Qt paints the same widgets at 3x to 5x), plus the pages as WebView2 renders them.
#include "ui/MainWindow.h"
#include "app/Edition.h"
#include "core/WebView.h"
#include "features/FaviconCache.h"
#include "model/Workspace.h"
#include "perf/AdaptivePerformance.h"
#include "storage/Database.h"
#include "ui/BrowserTab.h"
#include "ui/Dialogs.h"
#include "ui/Popovers.h"
#include "ui/QuickSwitcher.h"
#include "ui/SplitView.h"
#include "ui/Theme.h"
#include "ui/redesign/BookmarksPopover.h"
#include "ui/redesign/DiagnosticsPanel.h"
#include "ui/redesign/LibraryWindow.h"
#include "ui/redesign/MediaController.h"
#include "ui/redesign/ResourceIndicator.h"
#include "ui/redesign/SetupFlow.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <deque>

namespace sb {
namespace {
struct Cap {
    QString dir;
    QJsonObject index;
    std::deque<std::pair<int, std::function<void()>>> steps;       // delay before the step (ms), step
    QStringList log;
    int pending = 0;
};
Cap* C = nullptr;

QJsonArray rectJson(const QRect& r) { return {r.x(), r.y(), r.width(), r.height()}; }
void pump(int rounds = 5) { for (int i = 0; i < rounds; ++i) QCoreApplication::processEvents(QEventLoop::AllEvents, 40); }

void describe(QWidget* root, QWidget* w, QJsonArray& out, int depth) {
    if (depth > 7) return;
    for (QObject* o : w->children()) {
        auto* c = qobject_cast<QWidget*>(o);
        if (!c || c->isWindow() || !c->isVisibleTo(root) || c->width() < 3 || c->height() < 3) continue;
        out.append(QJsonObject{{"name", c->objectName()}, {"class", QString::fromLatin1(c->metaObject()->className())},
                               {"tip", c->toolTip().section('\n', 0, 0)}, {"rect", rectJson(QRect(c->mapTo(root, QPoint(0, 0)), c->size()))}, {"depth", depth}});
        describe(root, c, out, depth + 1);
    }
}

void snap(QWidget* w, const QString& name, qreal dpr) {
    if (!w) { C->log << name + ": no widget"; return; }
    pump(3);
    QPixmap pm(QSize(qRound(w->width() * dpr), qRound(w->height() * dpr)));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    // Qt hands tool buttons a 1x icon raster when a widget is rendered off screen: draw those icons again at full size.
    struct Btn { QToolButton* b; QIcon icon; };
    QList<Btn> btns;
    for (auto* b : w->findChildren<QToolButton*>()) {
        if (!b->isVisibleTo(w) || b->window() != w->window() || b->icon().isNull() || b->toolButtonStyle() != Qt::ToolButtonIconOnly) continue;
        btns << Btn{b, b->icon()};
        QPixmap blank(b->iconSize()); blank.fill(Qt::transparent);
        b->setIcon(QIcon(blank));
    }
    w->render(&pm, QPoint(), QRegion(), QWidget::DrawChildren | (w->testAttribute(Qt::WA_TranslucentBackground) ? QWidget::RenderFlags() : QWidget::DrawWindowBackground));
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        for (const Btn& x : btns) {
            const QSize is = x.b->iconSize();
            const QPixmap ip = x.icon.pixmap(is, 6.0, x.b->isEnabled() ? QIcon::Normal : QIcon::Disabled, x.b->isChecked() ? QIcon::On : QIcon::Off);
            const QSizeF ds = ip.deviceIndependentSize();
            const QPointF c = QRectF(QPointF(x.b->mapTo(w, QPoint(0, 0))), QSizeF(x.b->size())).center();
            p.drawPixmap(QRectF(c.x() - ds.width() / 2, c.y() - ds.height() / 2, ds.width(), ds.height()), ip, QRectF(ip.rect()));
        }
    }
    for (const Btn& x : btns) x.b->setIcon(x.icon);
    pm.save(QDir(C->dir).filePath(name + ".png"), "PNG", 60);
    QJsonArray parts;
    describe(w, w, parts, 0);
    C->index[name] = QJsonObject{{"size", QJsonArray{w->width(), w->height()}}, {"dpr", dpr}, {"global", rectJson(QRect(w->mapToGlobal(QPoint(0, 0)), w->size()))}, {"parts", parts}};
}

void grabPage(WebView* v, const QString& name, double scale) {
    if (!v || !v->isReady()) { C->log << name + ": page not ready"; return; }
    ++C->pending;
    const QSize s = v->size();
    v->callDevTools("Page.captureScreenshot",
        QJsonObject{{"format", "jpeg"}, {"quality", 94}, {"clip", QJsonObject{{"x", 0}, {"y", 0}, {"width", s.width()}, {"height", s.height()}, {"scale", scale}}}},
        [name, s, scale](const QString& json) {
            --C->pending;
            const QByteArray b = QByteArray::fromBase64(QJsonDocument::fromJson(json.toUtf8()).object().value("data").toString().toLatin1());
            QFile f(QDir(C->dir).filePath(name + ".jpg"));
            if (!b.isEmpty() && f.open(QIODevice::WriteOnly)) f.write(b); else C->log << name + ": empty page capture";
            C->index[name] = QJsonObject{{"size", QJsonArray{s.width(), s.height()}}, {"dpr", scale}};
        });
}

void typeInto(QLineEdit* e, const QString& s) {
    for (QChar ch : s) {
        QKeyEvent down(QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));
        QApplication::sendEvent(e, &down);
    }
}
void runNext(QObject* ctx) {
    if (C->steps.empty()) return;
    auto s = C->steps.front();
    C->steps.pop_front();
    QTimer::singleShot(s.first, ctx, [ctx, s] {
        s.second();
        auto* t = new QTimer(ctx);                                  // page captures must finish before the next step moves the page
        auto* n = new int(0);
        QObject::connect(t, &QTimer::timeout, ctx, [t, n, ctx] {
            if (C->pending > 0 && ++*n < 100) return;
            t->stop(); t->deleteLater(); delete n;
            runNext(ctx);
        });
        t->start(40);
    });
}
} // namespace

void MainWindow::trailerCapture(const QString& outDir) {
    C = new Cap;
    const Edition ed = EditionManager::instance()->edition();
    C->dir = outDir + "/" + EditionPolicy::id(ed);
    QDir().mkpath(C->dir);
    auto at = [](int ms, std::function<void()> f) { C->steps.push_back({ms, std::move(f)}); };
    auto* ws = Workspace::instance();
    const QString assets = qEnvironmentVariable("ATLAS_CAPTURE_PAGES") + "/assets/";
    auto page = [](const char* host, bool dark) { return QUrl(QString("https://%1.example/%1.html%2").arg(QLatin1String(host), dark ? "?dark" : "")); };
    for (const char* h : {"fieldnotes", "orbit", "axiom", "stillwave", "specimen", "almanac"})
        FaviconCache::instance()->store(QUrl(QString("https://%1.example").arg(QLatin1String(h))), QIcon(assets + "fav-" + h + ".png"));

    // ---- demo content: the three default Spaces, pins, a folder, notes, tasks, bookmarks
    QString sp[3];
    for (int i = 0; i < 3 && i < ws->spaces().size(); ++i) sp[i] = ws->spaces()[i].id;
    Database::setSetting("zoom.autoFit", false);
    m_customSidebar = 292;                                           // the sidebar can be dragged between 200 and 380 px
    for (int i = 0; i < 3; ++i)
        for (const auto& p : ws->pins(sp[i])) ws->removePin(p.id);
    for (int i = 0; i < 3; ++i)
        for (const auto& p : ws->favorites(sp[i])) ws->removePin(p.id);
    struct Fav { const char *t, *h; };
    const Fav favs[3][3] = {{{"Field Notes", "fieldnotes"}, {"Stillwave", "stillwave"}, {"Almanac", "almanac"}},
                            {{"Orbit", "orbit"}, {"Specimen", "specimen"}, {"Field Notes", "fieldnotes"}},
                            {{"Axiom", "axiom"}, {"Almanac", "almanac"}, {"Stillwave", "stillwave"}}};
    for (int i = 0; i < 3; ++i)
        for (const auto& f : favs[i]) ws->addPin(sp[i], f.t, QString("https://%1.example").arg(f.h), {}, true);
    const auto folder = ws->addFolder(sp[0], "Reading");
    ws->addPin(sp[0], "The Long Light", "https://fieldnotes.example/fieldnotes.html", folder.id);
    ws->addPin(sp[0], "Sky Almanac", "https://almanac.example/almanac.html", folder.id);
    const auto fw = ws->addFolder(sp[1], "Launch");
    ws->addPin(sp[1], "Launch plan", "https://orbit.example/orbit.html", fw.id);
    ws->addPin(sp[1], "Type specimen", "https://specimen.example/specimen.html", fw.id);
    const auto fs = ws->addFolder(sp[2], "Lectures");
    ws->addPin(sp[2], "Eigenvectors, visually", "https://axiom.example/axiom.html", fs.id);
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    int k = 0;
    for (const char* t : {"Ideas for the autumn trip", "Lens checklist", "Reading list"})
        Database::exec("INSERT INTO notes(id,title,body,created,updated) VALUES(?,?,?,?,?)", {Database::newId(), QString(t), "", now, now - k++});
    k = 0;
    for (const char* t : {"Finish the launch plan", "Review lesson 7", "Call the hut"})
        Database::exec("INSERT INTO tasks(id,text,done,day,position) VALUES(?,?,?,?,?)", {Database::newId(), QString(t), k == 0 ? 1 : 0, QDate::currentDate().toString(Qt::ISODate), k}), ++k;
    showNormal();
    move(120, 40);
    resize(1440, 900);
    Theme::instance()->setMode(Theme::Mode::Light);
    auto extra = [=, this](const char* host, const char* title, int space) {   // more tabs of the same demo sites, own titles
        if (ws->currentSpaceId() != sp[space]) ws->setCurrentSpace(sp[space]);
        QUrl u = page(host, false);
        u.setQuery(QString("still&t=%1").arg(QString::fromLatin1(QUrl::toPercentEncoding(title))));
        if (auto* t = newTab(u, true)) t->setKeepAwake(true);
    };
    auto tabs = std::make_shared<QHash<QString, QPointer<BrowserTab>>>();
    auto open = [=, this](const char* host, int space) {
        if (ws->currentSpaceId() != sp[space]) ws->setCurrentSpace(sp[space]);
        (*tabs)[host] = newTab(page(host, false), true);
        if ((*tabs)[host]) (*tabs)[host]->setKeepAwake(true);
    };
    at(2500, [=] { extra("fieldnotes", "Winter in Abisko", 0); });
    at(1800, [=] { extra("almanac", "Moon phases, January", 0); });
    at(1800, [=] { extra("orbit", "Release notes", 1); });
    at(1800, [=] { extra("specimen", "Type scale", 1); });
    at(1800, [=] { extra("axiom", "Matrices as motion", 2); });
    at(1800, [=] { extra("axiom", "Fourier, by hand", 2); });
    at(1800, [=] { open("almanac", 0); });
    at(3000, [=] { open("stillwave", 0); });
    at(3000, [=] { open("fieldnotes", 0); });
    at(2500, [=] { open("specimen", 1); });
    at(2500, [=] { open("orbit", 1); });
    at(2500, [=] { open("almanac", 2); (*tabs)["almanac2"] = (*tabs)["almanac"]; });
    at(2500, [=] { open("axiom", 2); });
    at(500, [=] { ws->setCurrentSpace(sp[0]); (*tabs)["almanac"] = nullptr; for (auto* t : spaceTabs(sp[0])) if (t->url().host().startsWith("almanac") && !t->url().hasQuery()) (*tabs)["almanac"] = t; });

    // Real extensions from the Chrome Web Store, installed by Atlas's own installer (uBlock Origin Lite, Dark Reader).
    at(500, [=, this] { installFromWebStore("ddkjiahejlhfcafbddmgiahcphecmpfh"); });
    at(12000, [=, this] {                                            // extensions may open their own welcome tab: close it
        QList<BrowserTab*> extra;
        for (auto* t : m_tabs) if (!t->url().host().endsWith(".example") && !t->isBlank()) extra << t;
        for (auto* t : extra) { C->log << "closed extra tab " + t->url().toString(); closeTab(t); }
        if ((*tabs)["fieldnotes"]) activateTab((*tabs)["fieldnotes"]);
    });

    auto quiet = [this] {
        if (m_toast) m_toast->hide();
        if (m_omnibox) { m_omnibox->deselect(); m_omnibox->clearFocus(); m_omnibox->deselect(); }
        if (auto* f = QApplication::focusWidget()) if (qobject_cast<QLineEdit*>(f)) f->clearFocus();
    };
    auto palette = [=, this](const QString& tag, const QString& text, int settleMs, const QString& name) {
        at(200, [=, this] { m_palette->open(); snap(m_palette, name + "-00" + tag, 5); });
        for (int i = 1; i <= text.size(); ++i)
            at(110, [=, this] {
                if (auto* e = m_palette->findChild<QLineEdit*>()) { if (i == 1) e->clear(); typeInto(e, text.mid(i - 1, 1)); }
                snap(m_palette, QString("%1-%2%3").arg(name).arg(i, 2, 10, QChar('0')).arg(tag), 5);
            });
        at(settleMs, [=, this] { snap(m_palette, name + "-end" + tag, 5); m_palette->hide(); });
    };

    for (const bool dark : {false, true}) {
        const QString tag = dark ? "-dark" : "-light";
        at(300, [=, this] {
            Theme::instance()->setMode(dark ? Theme::Mode::Dark : Theme::Mode::Light);
            for (const char* h : {"fieldnotes", "orbit", "axiom"}) if (auto t = (*tabs)[h]) if (t->view()) t->view()->navigate(page(h, dark));
        });
        // each Space with its own tabs
        const char* hosts[3] = {"fieldnotes", "orbit", "axiom"};
        for (int i = 0; i < 3; ++i) {
            at(400, [=, this] { ws->setCurrentSpace(sp[i]); if ((*tabs)[hosts[i]]) activateTab((*tabs)[hosts[i]]); });
            at(2200, [=, this] { quiet(); snap(this, QString("win-%1%2").arg(hosts[i]).arg(tag), 3); grabPage(activeView(), QString("page-%1%2").arg(hosts[i]).arg(tag), 3); });
        }
        // other pages
        at(300, [=, this] { ws->setCurrentSpace(sp[1]); if ((*tabs)["specimen"]) activateTab((*tabs)["specimen"]); });
        at(1500, [=, this] { quiet(); snap(this, "win-specimen" + tag, 3); if (!dark) grabPage(activeView(), "page-specimen", 3); });
        at(300, [=, this] { ws->setCurrentSpace(sp[0]); if ((*tabs)["almanac"]) activateTab((*tabs)["almanac"]); });
        at(1500, [=, this] { quiet(); snap(this, "win-almanac" + tag, 3); if (!dark) grabPage(activeView(), "page-almanac", 3); });
        // media: the page is really playing
        at(300, [=, this] { if ((*tabs)["stillwave"]) activateTab((*tabs)["stillwave"]); });
        at(2500, [=, this] { quiet(); m_mediaCtl->refreshAll(); });
        at(300, [=, this] {
            QPointer<BrowserTab> t = (*tabs)["stillwave"];
            if (!t || !t->view()) return;
            ++C->pending;
            t->view()->callDevTools("Runtime.evaluate", QJsonObject{{"expression", "(async()=>{var a=document.getElementById('a'),e='';try{if(a.paused)await a.play()}catch(x){e=''+x;try{a.muted=true;await a.play()}catch(y){e+=' / '+y}}if(a.currentTime<80)a.currentTime=84;a.muted=false;a.volume=.6;var s=__sbMedia.state();s.err=e;return JSON.stringify(s)})()"},
                                                                     {"awaitPromise", true}, {"userGesture", true}, {"returnByValue", true}},
                [=, this](const QString& json) {
                    --C->pending;
                    const QString v = QJsonDocument::fromJson(json.toUtf8()).object().value("result").toObject().value("value").toString();
                    C->log << "media state " + (v.isEmpty() ? json.left(400) : v);
                    if (t && !v.isEmpty()) m_mediaCtl->onState(t, QJsonDocument::fromJson(v.toUtf8()).object());
                });
        });
        at(1500, [=, this] { quiet(); snap(this, "win-stillwave" + tag, 3); if (!dark) grabPage(activeView(), "page-stillwave", 3); });
        at(300, [=, this] { if ((*tabs)["stillwave"]) m_mediaCtl->select((*tabs)["stillwave"]); m_mediaCtl->openPopover(m_mediaCtl->button()); });
        at(1200, [=, this] { snap(m_mediaCtl->popover(), "pop-media" + tag, 5); if (auto* p = m_mediaCtl->popover()) p->hide(); });
        at(200, [=, this] { if (auto t = (*tabs)["stillwave"]) if (t->view()) t->view()->callDevTools("Runtime.evaluate", QJsonObject{{"expression", "document.getElementById('a').pause()"}}, [](const QString&) {}); });
        at(300, [=, this] { AdaptivePerformance::instance()->sampleNow(); });
        at(1200, [=, this] { m_ramInd->openDetails(m_ramInd); });
        at(500, [=, this] { snap(QApplication::activePopupWidget(), "pop-ram" + tag, 5); if (auto* p = QApplication::activePopupWidget()) p->close(); });
        // New Tab
        at(300, [=, this] { newTab(); });
        at(1500, [=, this] { quiet(); snap(this, "win-newtab" + tag, 3); if (m_active && m_active->isBlank()) closeTab(m_active); });
        // layouts: icon rail, hidden sidebar, tabs on top, Zen
        at(400, [=, this] { if ((*tabs)["fieldnotes"]) activateTab((*tabs)["fieldnotes"]); setRail(true); });
        at(1600, [=, this] { quiet(); snap(this, "win-rail" + tag, 3); grabPage(activeView(), "page-rail" + tag, 2); setRail(false); });
        at(700, [=, this] { setTopTabs(true); for (auto* b : findChildren<QTabBar*>()) b->setTabsClosable(false); });
        at(1600, [=, this] { quiet(); snap(this, "win-toptabs" + tag, 3); grabPage(activeView(), "page-toptabs" + tag, 2); setTopTabs(false); });
        at(700, [=, this] { setSidebarDrawer(true); });
        at(1600, [=, this] { quiet(); snap(this, "win-hidden" + tag, 3); grabPage(activeView(), "page-hidden" + tag, 2); setSidebarDrawer(false); });
        at(900, [=, this] { setZenMode(true); });
        at(4500, [=, this] { quiet(); snap(this, "win-zen" + tag, 3); setZenMode(false); });
        // Ctrl+K
        at(800, [=, this] { if ((*tabs)["fieldnotes"]) activateTab((*tabs)["fieldnotes"]); });
        palette(tag, "northern lights", 1600, "pal-google");
        palette(tag, "@yt lofi study mix", 700, "pal-yt");
        palette(tag, "@gh atlas browser", 700, "pal-gh");
        palette(tag, "split view", 700, "pal-split");
        palette(tag, "> settings", 700, "pal-settings");
        palette(tag, "switch to", 700, "pal-mode");
        // Settings, library
        at(300, [=, this] {
            for (const char* p : {"mode", "appearance", "toolbar", "privacy", "performance", "shortcuts"}) {
                SettingsDialog d(this);
                d.openPage(p);
                d.show();
                pump(6);
                snap(&d, QString("set-%1%2").arg(p, tag), 4);
                d.close();
            }
        });
        if (ed == Edition::Premium)
            at(500, [=, this] { openDiagnostics(); pump(8); snap(m_diag, "diag" + tag, 4); if (m_diag) m_diag->close(); });
        at(400, [=, this] {
            SetupFlow flow(SetupFlow::Purpose::FirstRun, this);
            flow.show();
            for (int i : {0, 3, 4, 5}) { flow.showPageForTest(i); if (!flow.isVisible()) break; pump(5); snap(&flow, QString("setup-%1%2").arg(i).arg(tag), 4); }
            flow.close();
        });
        // Split View: two, then four real pages
        at(400, [=, this] { ws->setCurrentSpace(sp[1]); if ((*tabs)["orbit"]) activateTab((*tabs)["orbit"]); splitAdd((*tabs)["specimen"]); });
        auto shootSplit = [=, this](const QString& name) {
            quiet();
            snap(this, name + tag, 3);
            if (auto* sv = splitFor(sp[1])) {
                int n = 0;
                for (auto* t : sv->tabs()) {
                    if (!t->view()) continue;
                    const QString pn = QString("page-%1-%2%3").arg(name).arg(n++).arg(tag);
                    C->index[pn + "-rect"] = rectJson(QRect(t->view()->mapTo(this, QPoint(0, 0)), t->view()->size()));
                    grabPage(t->view(), pn, 3);
                }
            }
        };
        at(2500, [=] { shootSplit("split2"); });
        at(400, [=, this] { (*tabs)["s3"] = newTab(page("axiom", dark), false); (*tabs)["s4"] = newTab(page("almanac", dark), false); splitAdd((*tabs)["s3"]); splitAdd((*tabs)["s4"]); });
        at(4000, [=] { shootSplit("split4"); });
        at(400, [=, this] { unsplit(); for (const char* s : {"s3", "s4"}) if ((*tabs)[s]) closeTab((*tabs)[s]); });
        // a tall window for the vertical film
        at(600, [=, this] { ws->setCurrentSpace(sp[0]); if ((*tabs)["fieldnotes"]) activateTab((*tabs)["fieldnotes"]); resize(720, 1000); });
        at(1800, [=, this] { quiet(); snap(this, "tall-fieldnotes" + tag, 3); grabPage(activeView(), "page-tall-fieldnotes" + tag, 3); setRail(true); });
        at(1500, [=, this] { quiet(); snap(this, "tall-rail" + tag, 3); grabPage(activeView(), "page-tall-rail" + tag, 3); setRail(false); });
        at(600, [=, this] { resize(1440, 900); });
    }
    // Dark Reader darkens pages, so it is installed only after every page has been photographed.
    at(500, [=, this] { installFromWebStore("eimadpbcbfnmbkopoojfekhnkhdbieeh"); });
    at(12000, [=, this] {
        QList<BrowserTab*> more;
        for (auto* t : m_tabs) if (!t->url().host().endsWith(".example") && !t->isBlank()) more << t;
        for (auto* t : more) { C->log << "closed extra tab " + t->url().toString(); closeTab(t); }
        ws->setCurrentSpace(sp[0]);
        if ((*tabs)["fieldnotes"]) activateTab((*tabs)["fieldnotes"]);
    });
    for (const bool dark : {false, true}) {
        const QString tag = dark ? "-dark" : "-light";
        at(300, [=] { Theme::instance()->setMode(dark ? Theme::Mode::Dark : Theme::Mode::Light); });
        at(900, [=, this] { quiet(); snap(this, "win-ext" + tag, 3); toggleExtensions(); });
        at(2500, [=, this] { snap(m_extPop, "pop-extensions" + tag, 5); if (m_extPop) m_extPop->hide(); });
        at(300, [=, this] { SettingsDialog d(this); d.openPage("extensions"); d.show(); pump(6); snap(&d, "set-extensions" + tag, 4); d.close(); });
    }
    // Bookmarks go in last: with bookmarks the sidebar also lists them, and the windows above should show the tabs.
    at(300, [=, this] {
        struct BM { const char *t, *u, *f; };
    for (int i = 0; i < 3; ++i) {
        const auto root = ws->ensureBookmarksRoot(sp[i]);
        QHash<QString, QString> fold;
        for (const BM& b : {BM{"The Long Light", "https://fieldnotes.example/fieldnotes.html", "Reading"}, BM{"Winter in Abisko", "https://fieldnotes.example/winter.html", "Reading"},
                            BM{"Eigenvectors, visually", "https://axiom.example/axiom.html", "Study"}, BM{"Fourier, by hand", "https://axiom.example/fourier.html", "Study"},
                            BM{"Launch plan", "https://orbit.example/orbit.html", ""}, BM{"Instrument Serif", "https://specimen.example/specimen.html", ""},
                            BM{"Sky Almanac", "https://almanac.example/almanac.html", ""}, BM{"Focus Mix", "https://stillwave.example/stillwave.html", ""}}) {
            QString f = root.id;
            if (*b.f) { if (!fold.contains(b.f)) fold[b.f] = ws->addFolder(sp[i], b.f, root.id).id; f = fold[b.f]; }
            ws->addBookmark(sp[i], b.t, b.u, f);
        }
    }
    });
    for (const bool dark : {false, true}) {
        const QString tag = dark ? "-dark" : "-light";
        at(300, [=, this] { Theme::instance()->setMode(dark ? Theme::Mode::Dark : Theme::Mode::Light); delete m_bmPop.data(); });
        at(900, [=, this] { quiet(); snap(this, "win-bookmarks" + tag, 3); });
        at(400, [=, this] { const QRect win(mapToGlobal(QPoint(0, 0)), size()); bookmarksPopover()->openAt(QRect(win.right() - 420, win.top() + 4, 28, 28), win); });
        at(900, [=, this] {
            if (auto* t = bookmarksPopover()->tree()) t->expandAll();
            pump(4);
            for (auto* e : bookmarksPopover()->findChildren<QLineEdit*>()) e->clearFocus();
            snap(bookmarksPopover(), "pop-bookmarks" + tag, 5);
            bookmarksPopover()->hide();
        });
        at(500, [=, this] { openLibrary("bookmarks"); pump(8); snap(m_library, "lib-bookmarks" + tag, 4); if (m_library) m_library->close(); });
    }
    at(300, [=, this] { for (int i = 0; i < 3; ++i) { const auto roots = ws->bookmarkRoots(sp[i]); for (const auto& r : roots) ws->removeFolder(r.id); } });
    // Theme presets (Balanced, Premium)
    if (ed != Edition::Minimal) {
        for (const auto& p : Theme::presets())
            for (const bool dark : {false, true}) {
                at(300, [=] { Theme::instance()->setPreset(p.id); Theme::instance()->setMode(dark ? Theme::Mode::Dark : Theme::Mode::Light); });
                at(900, [=, this] { quiet(); snap(this, QString("preset-%1%2").arg(p.id, dark ? "-dark" : "-light"), 2); });
            }
    }
    at(500, [this, outDir] {
        C->index["_log"] = QJsonArray::fromStringList(C->log);
        QFile f(QDir(C->dir).filePath("index.json"));
        if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(C->index).toJson(QJsonDocument::Compact));
        qApp->exit(0);
    });
    runNext(this);
}

} // namespace sb
