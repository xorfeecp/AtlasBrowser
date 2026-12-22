// CI reliability test: tab, split and session lifecycle, repeated. Runs inside the real AtlasBrowser-Redesign.exe on the
// Windows runner (tests/smoke/run-smoke.ps1). Each check looks at the browser's own state after the action: the tab list,
// the page stack, the live BrowserTab objects, the session rows that would be saved, and the engine's page processes.
#include "ui/MainWindow.h"
#include "core/Engine.h"
#include "perf/AdaptivePerformance.h"
#include "core/WebView.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include "ui/BrowserTab.h"
#include "ui/SplitView.h"
#include "ui/redesign/MediaController.h"
#include "ui/redesign/BookmarksPopover.h"
#include "ui/QuickSwitcher.h"
#include "ui/StartPage.h"
#include "features/Search.h"
#include <QPushButton>
#include <QApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QPointer>
#include <QSet>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

namespace sb {

namespace {
using Step = std::function<void(std::function<void()>)>;

// Runs async steps one after another; each step calls next() when it is done.
void runSteps(QObject* ctx, std::shared_ptr<QList<Step>> steps, int i, std::function<void()> done) {
    if (i >= steps->size()) { done(); return; }
    (*steps)[i]([ctx, steps, i, done] { QTimer::singleShot(0, ctx, [ctx, steps, i, done] { runSteps(ctx, steps, i + 1, done); }); });
}

void flushDeletes() {
    for (int k = 0; k < 4; ++k) {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
    }
}

QString page(const QTemporaryDir& dir, int n) {
    const QString path = dir.filePath(QStringLiteral("tab%1.html").arg(n));
    if (!QFile::exists(path)) {
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(QStringLiteral("<!doctype html><title>Tab %1</title><body style='font:16px Segoe UI;padding:30px'>"
                                   "<h1>Tab %1</h1><a href='tab%2.html'>next</a></body>").arg(n).arg(n + 1).toUtf8());
    }
    return path;
}
} // namespace

void MainWindow::smokeTabs(SmokeCheck check, std::function<void()> done) {
    auto dir = std::make_shared<QTemporaryDir>();
    auto steps = std::make_shared<QList<Step>>();
    const QString space = Workspace::instance()->currentSpaceId();
    const int baseTabs = int(m_tabs.size());
    const int baseStack = m_stack->count();
    auto liveTabs = [this] { return int(m_stack->findChildren<BrowserTab*>().size()); };
    const int baseLive = liveTabs();
    auto procs = std::make_shared<int>(Engine::instance()->memoryBreakdown().pageProcesses);
    AdaptivePerformance::instance()->sampleNow();
    auto memBefore = std::make_shared<int>(int(AdaptivePerformance::instance()->last().atlasMb));

    // State that must hold after any close: no stale pointers, no leftover pages, one session row per open tab.
    auto consistent = [this, space](QString* why) {
        QStringList bad;
        if (m_active && !m_tabs.contains(m_active)) bad << "active tab is not in the tab list";
        if (m_active && m_active->spaceId() == space && m_stack->currentWidget() != m_active
            && !(splitFor(space) && m_stack->currentWidget() == splitFor(space)))
            bad << "the visible page is not the active tab";
        if (!m_active && !spaceTabs(space).isEmpty()) bad << "tabs open but none active";
        if (!m_active && spaceTabs(space).isEmpty() && m_stack->currentWidget() != m_empty) bad << "empty space doesn't show the empty page";
        QSet<QString> ids;
        for (auto* t : m_tabs) { if (ids.contains(t->id())) bad << "duplicate tab id " + t->id(); ids.insert(t->id()); }
        const auto rows = sessionSnapshot();
        QSet<QString> rowIds;
        for (const auto& r : rows) {
            if (rowIds.contains(r.id)) bad << "duplicate session row";
            rowIds.insert(r.id);
            if (!ids.contains(r.id)) bad << "session row for a closed tab";
        }
        for (const auto& [sp, id] : m_activeBySpace.asKeyValueRange())
            if (!id.isEmpty() && !tabById(id)) bad << "remembered active tab is closed (" + sp.left(6) + ")";
        if (why) *why = bad.join("; ");
        return bad.isEmpty();
    };

    // 1. Open and close 12 tabs, three rounds, in mixed order (active, background, last, middle).
    for (int round = 0; round < 3; ++round) {
        steps->push_back([=](std::function<void()> next) {
            QList<QPointer<BrowserTab>> opened;
            for (int i = 0; i < 12; ++i)
                opened << newTab(QUrl::fromLocalFile(page(*dir, round * 12 + i)), i % 3 == 0);
            QTimer::singleShot(2500, this, [=] {
                const int open = int(m_tabs.size());
                int closed = 0;
                auto close = [&](BrowserTab* t) { if (t && m_tabs.contains(t)) ++closed; closeTab(t); };
                const int recentBefore = int(m_closedUrls.size());
                if (m_active && opened.contains(QPointer<BrowserTab>(m_active))) close(m_active);
                for (int i = int(opened.size()) - 1; i >= 0; i -= 2) if (opened[i]) close(opened[i]);
                for (const auto& t : opened) if (t) close(t);     // half of these were closed above: must be no-ops
                const int recentAdded = std::min(25, int(m_closedUrls.size())) - std::min(25, recentBefore);
                flushDeletes();
                QString why;
                const bool ok = consistent(&why);
                check(QStringLiteral("tabs: open 12 and close them, round %1").arg(round + 1),
                      ok && closed == 12 && int(m_tabs.size()) == baseTabs && m_stack->count() == baseStack && liveTabs() == baseLive,
                      QStringLiteral("%1 open -> %2 closed (repeat closes ignored); tabs %3 (start %4), pages %5 (start %6), "
                                     "live tab objects %7 (start %8), recently-closed list +%9%10")
                          .arg(open).arg(closed).arg(m_tabs.size()).arg(baseTabs).arg(m_stack->count()).arg(baseStack)
                          .arg(liveTabs()).arg(baseLive).arg(recentAdded).arg(why.isEmpty() ? QString() : "; " + why));
                next();
            });
        });
    }

    // 2. Page processes go away with the tabs (renderers are not left behind).
    steps->push_back([=](std::function<void()> next) {
        QTimer::singleShot(4000, this, [=] {
            const int now = Engine::instance()->memoryBreakdown().pageProcesses;
            check("tabs: closed tabs release their page processes", now <= *procs + 1,
                  QStringLiteral("%1 page processes before the rounds, %2 after").arg(*procs).arg(now));
            // Atlas's own memory after opening and closing 36 tabs: a leak per tab would show here.
            AdaptivePerformance::instance()->sampleNow();
            const int memAfter = int(AdaptivePerformance::instance()->last().atlasMb);
            check("tabs: Atlas memory returns after 36 tabs opened and closed", memAfter - *memBefore < 60,
                  QStringLiteral("%1 MB before, %2 MB after (%3%4 MB)").arg(*memBefore).arg(memAfter)
                      .arg(memAfter >= *memBefore ? "+" : "").arg(memAfter - *memBefore));
            next();
        });
    });

    // 3. Close every tab in the space: nothing ghostly is left, and nothing would come back on restart.
    steps->push_back([=](std::function<void()> next) {
        const auto all = spaceTabs(space);
        for (auto* t : all) closeTab(t);
        flushDeletes();
        QString why;
        const bool ok = consistent(&why);
        int rowsHere = 0;
        for (const auto& r : sessionSnapshot()) if (r.spaceId == space) ++rowsHere;
        check("tabs: closing every tab leaves an empty, clean window",
              ok && spaceTabs(space).isEmpty() && !m_active && m_stack->currentWidget() == m_empty && rowsHere == 0
                  && !m_mediaCtl->hasSessions(),
              QStringLiteral("closed %1; left %2 tab(s), %3 session row(s), active %4%5")
                  .arg(all.size()).arg(spaceTabs(space).size()).arg(rowsHere).arg(m_active ? "set" : "none")
                  .arg(why.isEmpty() ? QString() : "; " + why));
        next();
    });

    // 4. Split view: closing the active pane ends the split and shows the other page, never the closed one.
    steps->push_back([=](std::function<void()> next) {
        QPointer<BrowserTab> a = newTab(QUrl::fromLocalFile(page(*dir, 100)), true);
        QPointer<BrowserTab> b = newTab(QUrl::fromLocalFile(page(*dir, 101)), false);
        activateTab(a);
        splitAdd(b);
        QTimer::singleShot(1200, this, [=] {
            const bool splitOn = splitFor(space) && splitFor(space)->tabs().size() == 2;
            BrowserTab* closing = m_active;
            BrowserTab* other = closing == a.data() ? b.data() : a.data();
            closeTab(closing);
            flushDeletes();
            QString why;
            const bool ok = consistent(&why);
            check("split: closing the active pane keeps the other page",
                  splitOn && ok && !splitFor(space) && other && m_active == other && m_stack->currentWidget() == other
                      && other->parentWidget() == m_stack,
                  QStringLiteral("split before: %1; after: split %2, active %3%4").arg(splitOn ? "yes" : "no")
                      .arg(splitFor(space) ? "still on" : "off").arg(m_active == other ? "the other page" : "wrong tab")
                      .arg(why.isEmpty() ? QString() : "; " + why));
            // Background pane: close the one that is not focused.
            QPointer<BrowserTab> c = newTab(QUrl::fromLocalFile(page(*dir, 102)), true);
            splitAdd(other);
            QTimer::singleShot(900, this, [=] {
                BrowserTab* focused = m_active;
                BrowserTab* bg = focused == c.data() ? other : c.data();
                closeTab(bg);
                flushDeletes();
                QString why2;
                const bool ok2 = consistent(&why2);
                check("split: closing a background pane keeps the focused page",
                      ok2 && !splitFor(space) && m_active == focused && m_stack->currentWidget() == focused,
                      QStringLiteral("split %1, active %2%3").arg(splitFor(space) ? "still on" : "off")
                          .arg(m_active == focused ? "unchanged" : "changed").arg(why2.isEmpty() ? QString() : "; " + why2));
                for (auto* t : spaceTabs(space)) closeTab(t);
                flushDeletes();
                next();
            });
        });
    });

    // 5. Session restore: exactly the saved tabs come back, once, with the right one active.
    steps->push_back([=](std::function<void()> next) {
        QList<QPointer<BrowserTab>> mine;
        for (int i = 0; i < 3; ++i) mine << newTab(QUrl::fromLocalFile(page(*dir, 200 + i)), true);
        activateTab(mine[1]);
        QTimer::singleShot(1200, this, [=] {
            const auto rows = sessionSnapshot();
            QSet<QString> saved;
            for (const auto& r : rows) saved.insert(r.id);
            const QString activeId = mine[1] ? mine[1]->id() : QString();
            writeSession(rows);
            for (const auto& t : mine) if (t) closeTab(t);
            flushDeletes();
            Database::setSetting("session.forceRestore", true);
            restoreSession();
            Database::setSetting("session.forceRestore", true);
            restoreSession();                                    // a second restore must not add the tabs again
            QSet<QString> back;
            int dup = 0;
            for (auto* t : m_tabs) { if (back.contains(t->id())) ++dup; back.insert(t->id()); }
            showCurrent();
            const bool ok = back == saved && dup == 0 && m_active && m_active->id() == activeId;
            check("session: restore brings back exactly the saved tabs, once",
                  ok, QStringLiteral("saved %1, restored %2, duplicates %3, active %4").arg(saved.size()).arg(back.size())
                          .arg(dup).arg(m_active && m_active->id() == activeId ? "the same tab" : "a different tab"));
            for (auto* t : spaceTabs(space)) closeTab(t);
            flushDeletes();
            writeSession({});
            next();
        });
    });

    // 6. Navigation: 12 page loads in one tab, then Back returns to the page before.
    steps->push_back([=](std::function<void()> next) {
        QPointer<BrowserTab> t = newTab(QUrl::fromLocalFile(page(*dir, 300)), true);
        auto n = std::make_shared<int>(0);
        auto loads = std::make_shared<int>(0);
        auto conn = std::make_shared<QMetaObject::Connection>();
        auto go = std::make_shared<std::function<void()>>();
        auto timer = std::make_shared<QElapsedTimer>();
        timer->start();
        *go = [=] {
            if (!t || !t->view()) { check("navigation: 12 loads then Back", false, "tab or page gone"); next(); return; }
            if (*n >= 12) {
                QObject::disconnect(*conn);
                const QUrl before = t->url();
                const bool canBack = t->view()->canGoBack();
                t->view()->goBack();
                QTimer::singleShot(1500, this, [=] {
                    const bool ok = t && canBack && t->url() != before && t->url().fileName() == QStringLiteral("tab%1.html").arg(300 + 11);
                    check("navigation: 12 loads then Back", ok && *loads >= 12,
                          QStringLiteral("%1 loads in %2 ms, Back %3 (%4)").arg(*loads).arg(timer->elapsed())
                              .arg(canBack ? "available" : "not available").arg(t ? t->url().fileName() : QStringLiteral("tab gone")));
                    if (t) closeTab(t);
                    flushDeletes();
                    next();
                });
                return;
            }
            ++*n;
            t->view()->navigate(QUrl::fromLocalFile(page(*dir, 300 + *n)));
        };
        QTimer::singleShot(800, this, [=] {
            if (!t || !t->view()) { check("navigation: 12 loads then Back", false, "no page"); next(); return; }
            *conn = connect(t->view(), &WebView::navigationCompleted, this, [=](bool) { ++*loads; QTimer::singleShot(50, this, [go] { (*go)(); }); });
            (*go)();
        });
    });

    // 7. Reopen closed tab brings back the last closed address.
    steps->push_back([=](std::function<void()> next) {
        const QUrl u = QUrl::fromLocalFile(page(*dir, 400));
        BrowserTab* t = newTab(u, true);
        QTimer::singleShot(700, this, [=] {
            closeTab(t);
            const bool listed = !m_closedUrls.isEmpty() && m_closedUrls.last() == u;
            BrowserTab* again = listed ? newTab(m_closedUrls.takeLast()) : nullptr;
            check("tabs: reopen closed tab", listed && again && again->url() == u,
                  listed ? QStringLiteral("reopened %1").arg(u.fileName()) : QStringLiteral("not in the closed list"));
            if (again) closeTab(again);
            flushDeletes();
            next();
        });
    });

    // 8. Bookmarks: the star adds the page, the popover lists and finds it, Ctrl+K finds it, the New Tab row shows it
    //    when that option is on, and removing it clears the star. One store behind all of them.
    steps->push_back([=](std::function<void()> next) {
        const QUrl u = QUrl::fromLocalFile(page(*dir, 500));
        QPointer<BrowserTab> t = newTab(u, true);
        QTimer::singleShot(1200, this, [=] {
            auto* ws = Workspace::instance();
            const bool before = m_omnibox->isBookmarked();
            bookmarkCurrentPage();
            QCoreApplication::processEvents();
            const Pin p = ws->bookmarkForUrl(space, u);
            const bool starOn = m_omnibox->isBookmarked();
            auto* pop = bookmarksPopover();
            const bool shown = pop->isVisible();
            const int listed = pop->visibleBookmarkCount();
            const bool stored = Database::scalar("SELECT count(*) FROM pins WHERE id=?", {p.id}, 0).toInt() == 1;
            check("bookmarks: the star adds the page", !before && !p.id.isEmpty() && starOn && stored,
                  QStringLiteral("star %1 -> %2, saved %3").arg(before ? "on" : "off", starOn ? "on" : "off", stored ? "yes" : "no"));
            check("bookmarks: the popover opens and lists it", shown && listed >= 1,
                  QStringLiteral("%1, %2 bookmark(s) listed").arg(shown ? "open" : "not open").arg(listed));
            pop->hide();
            const auto hits = Search::instance()->bookmarkMatches("Tab 500", 5);
            bool found = false;
            for (const auto& h : hits) found |= QUrl(h.url) == u;
            check("bookmarks: Ctrl+K finds it", found, QStringLiteral("%1 match(es)").arg(hits.size()));
            // New Tab row: off by default, on when asked.
            const bool wasOn = StartPage::showsBookmarks();
            StartPage::setShowsBookmarks(true);
            QPointer<BrowserTab> blank = newTab({}, true);
            QTimer::singleShot(600, this, [=] {
                bool onPage = false;
                if (blank)
                    for (auto* b : blank->findChildren<QPushButton*>()) onPage |= b->isVisible() && b->toolTip() == p.url;
                StartPage::setShowsBookmarks(false);
                if (blank) { closeTab(blank); }
                QPointer<BrowserTab> blank2 = newTab({}, true);
                QTimer::singleShot(600, this, [=] {
                    bool hidden = true;
                    if (blank2)
                        for (auto* b : blank2->findChildren<QPushButton*>()) hidden &= !(b->isVisible() && b->toolTip() == p.url);
                    check("bookmarks: New Tab row follows the setting", onPage && hidden,
                          QStringLiteral("shown when on: %1, hidden when off: %2").arg(onPage ? "yes" : "no", hidden ? "yes" : "no"));
                    StartPage::setShowsBookmarks(wasOn);
                    if (blank2) closeTab(blank2);
                    if (t) activateTab(t);
                    ws->removePin(p.id);
                    QCoreApplication::processEvents();
                    check("bookmarks: removing it clears the star", !m_omnibox->isBookmarked() && ws->bookmarkForUrl(space, u).id.isEmpty(),
                          m_omnibox->isBookmarked() ? "star still on" : "star off");
                    if (t) closeTab(t);
                    flushDeletes();
                    next();
                });
            });
        });
    });

    runSteps(this, steps, 0, [this, dir, done] {
        newTab();                                   // leave the window as a user would have it: one New Tab
        done();
    });
}

} // namespace sb
