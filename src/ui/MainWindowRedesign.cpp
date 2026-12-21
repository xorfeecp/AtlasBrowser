// MainWindow: the redesign layer. Editions (Minimal / Balanced / Premium), the Adaptive Performance System,
// in-browser notifications, updates, mode switching with restart, crash-report consent, and the CI smoke test.
#include "ui/MainWindow.h"
#include "app/Diagnostics.h"
#include "app/Edition.h"
#include "app/Paths.h"
#include "app/UpdateManager.h"
#include "core/Engine.h"
#include "core/WebView.h"
#include "features/LiveFolderWorker.h"
#include "perf/AdaptivePerformance.h"
#include "storage/Database.h"
#include "storage/Migrations.h"
#include "ui/BrowserTab.h"
#include "ui/ExtensionToolbar.h"
#include "ui/Flagship.h"
#include "ui/Overlays.h"
#include "ui/QuickSwitcher.h"
#include "ui/Sidebar.h"
#include "ui/SplitView.h"
#include "ui/Theme.h"
#include "ui/design/Notifications.h"
#include "ui/redesign/ModeSwitchDialog.h"
#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPixmapCache>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <windows.h>

namespace sb {

// ================================================================================ start-up
void MainWindow::initRedesign() {
    m_notices = new NotificationCenter(this);
    m_notices->anchorRect = [this] { return contentGlobalRect(); };

    // ---- Adaptive Performance: Level 1 applied here, Level 2 offered as a notice.
    auto* ap = AdaptivePerformance::instance();
    ap->tabCounter = [this] {
        int awake = 0;
        for (auto* t : m_tabs) if (t->view() && !t->isSuspended()) ++awake;
        return qMakePair(awake, int(m_tabs.size()));
    };
    connect(ap, &AdaptivePerformance::minorActions, this, [this](const QList<PerfPolicy::Minor>& a) {
        QList<int> l;
        for (auto m : a) l << int(m);
        applyMinorPerf(l);
    });
    connect(ap, &AdaptivePerformance::recommend, this, [this](const PerfPolicy::Decision& d) {
        if (s_ephemeral) return;
        QList<int> r;
        for (auto x : d.recommend) r << int(x);
        offerOptimisation(d.reason, r);
    });
    connect(EditionManager::instance(), &EditionManager::leanChanged, this, [this] {
        Theme::instance()->init();          // Lean drops shadows / gradients: rebuild the tokens + QSS
        applyEditionPresentation();
    });

    // ---- Updates (redesign channel)
    m_updates = new UpdateManager(this);
    connect(m_updates, &UpdateManager::updateAvailable, this, &MainWindow::showUpdateNotice);
    connect(m_updates, &UpdateManager::upToDate, this, [this](bool asked) { if (asked) toast(tr("Atlas is up to date")); });
    connect(m_updates, &UpdateManager::checkFailed, this, [this](const QString& e, bool asked) { if (asked) toast(e); });
    connect(m_updates, &UpdateManager::failed, this, [this](const QString& e) {
        m_notices->post({"update", Notice::Warning, tr("The update didn't download"), e, {}, 8000, {}});
    });
    connect(m_updates, &UpdateManager::staged, this, [this] {
        m_notices->post({"update", Notice::Update, tr("Update ready"),
                         tr("Atlas %1 installs the next time you open Atlas. Nothing restarts now.").arg(m_updates->info().version),
                         {}, 10000, {}});
    });
    connect(m_updates, &UpdateManager::readyToInstall, this, [this] {
        saveSession();
        if (UpdateManager::applyStagedUpdate()) { close(); qApp->quit(); }
        else toast(tr("Couldn't start the installer"));
    });
    if (!s_ephemeral) m_updates->start();

    // ---- After a mode switch
    if (const int from = EditionManager::instance()->justSwitchedFrom(); from >= 0 && !s_ephemeral) {
        QTimer::singleShot(900, this, [this] {
            m_notices->post({"mode", Notice::Success, tr("Mode updated"),
                             tr("Atlas is now running in %1.").arg(EditionPolicy::displayName(EditionManager::instance()->edition())),
                             {}, 7000, {}});
        });
    }
    if (!s_ephemeral) QTimer::singleShot(5000, this, &MainWindow::offerCrashReports);
    if (!s_ephemeral && !Database::migrationReport().ok) {
        QTimer::singleShot(1200, this, [this] {
            m_notices->post({"migration", Notice::Warning, tr("Some new features are unavailable"),
                             tr("Atlas couldn't upgrade its database, so it kept your data exactly as it was. %1")
                                 .arg(Database::migrationReport().error), {}, 0, {}});
        });
    }
    ExtensionPopupHost::activePageProvider = [this] { return m_active ? m_active->url() : QUrl(); };
    applyEditionPresentation();
}

// Edition presentation: layout defaults the first time an edition is used, plus Lean Mode's resource rules.
void MainWindow::applyEditionPresentation() {
    auto* em = EditionManager::instance();
    const QString id = EditionPolicy::id(em->edition()) + (em->leanActive() ? "-lean" : "");
    if (!s_ephemeral && Database::setting("edition.layoutApplied").toString() != id) {
        Database::setSetting("edition.layoutApplied", id);
        switch (em->edition()) {
        case Edition::Minimal:
            if (m_topTabsMode) setTopTabs(false);
            if (em->leanActive()) setSidebarDrawer(true);          // Lean: hidden sidebar, every pixel for the page
            else { setSidebarDrawer(false); setRail(true); }      // Compact: 52px icon rail
            break;
        case Edition::Balanced:
        case Edition::Premium:
            if (m_drawer) setSidebarDrawer(false);
            if (m_rail) setRail(false);
            break;
        }
    }
    // Lean: no pre-warmed controller, no hover thumbnails, no previews, slower background timers, AI only on demand.
    const bool lean = em->leanActive();
    WebView::s_poolEnabled = !lean && !m_zen;
    if (lean) WebView::dropWarm();
    SidebarTree::s_previewsEnabled = !lean && !m_zen && Database::setting("ui.tabPreviews", true).toBool();
    if (lean) m_thumbTimer.stop(); else if (!m_thumbTimer.isActive()) m_thumbTimer.start();
    m_ramTimer.setInterval(lean ? 15000 : 5000);
    if (lean && m_ai && !m_ai->property("open").toBool()) m_ai->unload();
    // The header RAM pill is part of the classic (Minimal) look; Balanced keeps the header quiet, Premium shows
    // resources in its Diagnostics panel instead.
    if (m_modePill) m_modePill->setVisible(em->is(Edition::Minimal) && !m_zen);
    scheduleRebuild();
}

// ================================================================================ performance
void MainWindow::applyMinorPerf(const QList<int>& actions) {
    using M = PerfPolicy::Minor;
    EditionManager::instance()->setAdaptiveReducedMotion(actions.contains(int(M::ReduceMotion)));
    if (actions.contains(int(M::TrimInterfaceCaches))) {
        QPixmapCache::clear();
        WebView::dropWarm();
        if (m_ai && !m_ai->property("open").toBool()) m_ai->unload();     // hidden AI panel: free its renderer
    }
    const bool defer = actions.contains(int(M::DeferBackgroundWork));
    if (defer != m_perfDeferred) {
        m_perfDeferred = defer;
        if (defer) { m_thumbTimer.stop(); if (m_feeds) m_feeds->stop(); }
        else {
            if (!EditionManager::instance()->leanActive()) m_thumbTimer.start();
            if (m_feeds && !m_zen) m_feeds->start();
        }
    }
}

void MainWindow::offerOptimisation(const QString& reason, const QList<int>& recs) {
    using R = PerfPolicy::Recommendation;
    QStringList what;
    for (int r : recs) what << PerfPolicy::describe(R(r));
    Notice n;
    n.id = "perf";
    n.kind = Notice::Performance;
    n.title = tr("Atlas detected unusually high resource usage");
    n.text = reason + " " + tr("Would you like to optimise performance?") + "\n" + what.join(" · ");
    n.actions << Notice::Action{tr("Optimise now"), true, [this, recs] { optimiseNow(recs); }};
    n.actions << Notice::Action{tr("Later"), false, [] { AdaptivePerformance::instance()->snooze(); }};
    if (EditionManager::instance()->allows(Feature::ResourceDiagnostics))
        n.actions << Notice::Action{tr("Details"), false, [this] { openDiagnostics(); }};
    n.onClose = [] { AdaptivePerformance::instance()->snooze(); };
    m_notices->post(n);
}

void MainWindow::optimiseNow(const QList<int>& recs) {
    using R = PerfPolicy::Recommendation;
    auto* em = EditionManager::instance();
    QStringList done;
    bool leanTurnedOn = false;
    if (recs.contains(int(R::SleepInactiveTabs))) {
        int n = 0;
        for (auto* t : m_tabs) {
            if (t == m_active || !t->view() || t->keepAwake() || t->isPlayingAudio() || t->isSleeping()) continue;
            if (m_pip && m_pip->tab() == t) continue;
            if (auto* sv = splitFor(t->spaceId()); sv && sv->contains(t)) continue;
            if (t->sleep()) ++n;
        }
        if (n) done << tr("%n tab(s) asleep", "", n);
        scheduleRebuild();
    }
    if (recs.contains(int(R::EnableLean)) && !em->leanActive()) {
        if (em->is(Edition::Minimal)) em->setMinimalLean(true); else em->setLeanOption(true);   // never changes the edition
        leanTurnedOn = true;
        done << tr("Lean Mode on");
    }
    if (recs.contains(int(R::DisableHeavyFeatures))) {
        SidebarTree::s_previewsEnabled = false;
        em->setReducedMotion(true);
        done << tr("previews and animations paused");
    }
    QPixmapCache::clear();
    Notice n{"perf", Notice::Success, tr("Performance optimised"), done.isEmpty() ? tr("Nothing else to free up right now.") : done.join(" · "), {}, 9000, {}};
    if (leanTurnedOn)
        n.actions << Notice::Action{tr("Undo Lean Mode"), false, [em] {
            if (em->is(Edition::Minimal)) em->setMinimalLean(false); else em->setLeanOption(false);
        }};
    m_notices->post(n);
}

// ================================================================================ updates
void MainWindow::showUpdateNotice() {
    const auto& i = m_updates->info();
    m_sidebar->setUpdateAvailable(i.commit.left(7));
    Notice n;
    n.id = "update";
    n.kind = Notice::Update;
    n.title = tr("Atlas %1 is available").arg(i.version);
    n.text = i.notes + "\n" + tr("It installs automatically after %1 the next time you open Atlas.")
                                   .arg(QLocale().toString(i.deadline, QLocale::ShortFormat));
    n.actions << Notice::Action{tr("Update now"), true, [this] {
        m_notices->post({"update", Notice::Update, tr("Downloading the update…"), tr("Atlas restarts when it's ready."), {}, 0, {}});
        m_updates->updateNow();
    }};
    n.actions << Notice::Action{tr("Later"), false, [this] { m_updates->later(); }};
    m_notices->post(n);
}

// ================================================================================ crash reports
void MainWindow::offerCrashReports() {
    const QStringList pending = Diagnostics::pendingCrashRecords();
    if (pending.isEmpty() || !Diagnostics::crashReportsAllowed()) return;
    const QString path = pending.first();
    Notice n;
    n.id = "crash";
    n.kind = Notice::Warning;
    n.title = tr("Atlas closed unexpectedly last time");
    n.text = tr("You can share an anonymous crash record (version, mode, error code; no pages, history or personal data). "
                "It opens as a GitHub issue you review before sending.");
    n.actions << Notice::Action{tr("Review report"), true, [path] {
        QDesktopServices::openUrl(QUrl(Diagnostics::issueUrlFor(Diagnostics::readRecord(path))));
        Diagnostics::dismissRecord(path);
    }};
    n.actions << Notice::Action{tr("Don't send"), false, [path] { Diagnostics::dismissRecord(path); }};
    m_notices->post(n);
}

// ================================================================================ restart / mode switch
void MainWindow::restartAtlas(const QStringList& extraArgs) {
    saveSession();
    Database::setSetting("session.forceRestore", true);        // bring tabs back even if "restore tabs" is off
    QStringList args{QStringLiteral("--wait-pid=%1").arg(GetCurrentProcessId())};
    args += extraArgs;
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(), args)) {
        toast(tr("Couldn't restart Atlas. Close and reopen it to apply the change."));
        return;
    }
    s_ephemeral = true;                  // the session is saved; closing must not overwrite it
    close();
    qApp->quit();
}

void MainWindow::requestEditionSwitch(int edition) {
    if (edition < 0) { openSettings(); return; }
    const auto outcome = ModeSwitchDialog::ask(Edition(edition), this);
    if (outcome == ModeSwitchDialog::RestartNow) restartAtlas();
    else if (outcome == ModeSwitchDialog::Later)
        m_notices->post({"mode", Notice::Restart, tr("Atlas restart required"),
                         tr("%1 starts the next time you open Atlas.").arg(EditionPolicy::displayName(Edition(edition))),
                         {Notice::Action{tr("Restart now"), true, [this] { restartAtlas(); }},
                          Notice::Action{tr("Later"), false, {}}}, 0, {}});
}

// ================================================================================ smoke test (CI)
namespace {
struct Smoke {
    QJsonArray checks;
    QString report, shots, edition;
    void check(const QString& name, bool ok, const QString& detail) {
        checks.append(QJsonObject{{"name", name}, {"ok", ok}, {"detail", detail}});
    }
};
}

static void shoot(QWidget* w, const QString& dir, const QString& name) {
    if (dir.isEmpty() || !w) return;
    QScreen* sc = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
    const QRect g = w->frameGeometry();
    sc->grabWindow(0, g.x(), g.y(), g.width(), g.height()).save(QDir(dir).filePath(name + ".png"));
}

void MainWindow::runSmokeTest(const QString& reportPath) {
    auto* s = new Smoke;
    s->report = reportPath;
    s->shots = s_smokeShotsDir;
    s->edition = EditionPolicy::id(EditionManager::instance()->edition());
    const QString tag = "smoke-" + s->edition;
    QElapsedTimer* clock = new QElapsedTimer;
    clock->start();

    s->check("edition", true, s->edition);
    const auto& mig = Database::migrationReport();
    s->check("database schema", mig.ok && Migrations::currentVersion(Database::db()) == Migrations::latestVersion(),
             QStringLiteral("v%1 -> v%2 (latest %3) %4").arg(mig.from).arg(Migrations::currentVersion(Database::db()))
                 .arg(Migrations::latestVersion()).arg(mig.error));
    s->check("shared data folder", QFile::exists(Paths::dataRoot() + "/browser.db"), Paths::dataRoot());
    s->check("startup to first window", true, QStringLiteral("%1 ms since process start").arg(QDateTime::currentMSecsSinceEpoch() - s_processStartMs));

    QTemporaryDir* tmp = new QTemporaryDir;
    const QString page = tmp->filePath("smoke.html");
    QFile f(page);
    if (f.open(QIODevice::WriteOnly)) {
        f.write("<!doctype html><html><head><meta charset=utf-8><title>Atlas smoke page</title></head>"
                "<body style='font:16px Segoe UI;padding:40px'><h1>Atlas smoke page</h1><p>Rendered by WebView2.</p></body></html>");
        f.close();
    }
    BrowserTab* tab = newTab(QUrl::fromLocalFile(page), true);
    QPointer<BrowserTab> tp(tab);
    auto finish = [this, s, tmp, clock, tag](bool) {
        shoot(this, s->shots, tag + "-browser");
        // New Tab
        newTab();
        QTimer::singleShot(900, this, [this, s, tmp, clock, tag] {
            shoot(this, s->shots, tag + "-newtab");
            // Command palette with a site shortcut
            m_palette->open("@gh atlas");
            QTimer::singleShot(700, this, [this, s, tmp, clock, tag] {
                shoot(this, s->shots, tag + "-palette");
                m_palette->hide();
                // A performance notice, as users would see it
                offerOptimisation(tr("Open pages are using more memory than usual."),
                                  {int(PerfPolicy::Recommendation::SleepInactiveTabs), int(PerfPolicy::Recommendation::EnableLean)});
                QTimer::singleShot(700, this, [this, s, tmp, clock, tag] {
                    shoot(this, s->shots, tag + "-notice");
                    m_notices->dismiss("perf");
                    const auto sample = AdaptivePerformance::instance()->last();
                    s->check("resource sampling (Atlas vs engine)", true,
                             QStringLiteral("atlas %1 MB, engine %2 MB, avail %3/%4 MB")
                                 .arg(sample.atlasMb).arg(sample.engineMb).arg(sample.sysAvailMb).arg(sample.sysTotalMb));
                    int failed = 0;
                    for (const auto& c : s->checks) if (!c.toObject().value("ok").toBool()) ++failed;
                    QFile out(s->report);
                    if (out.open(QIODevice::WriteOnly))
                        out.write(QJsonDocument(QJsonObject{{"checks", s->checks}, {"elapsedMs", qint64(clock->elapsed())}})
                                      .toJson(QJsonDocument::Indented));
                    delete tmp;
                    delete clock;
                    delete s;
                    qApp->exit(failed ? 1 : 0);
                });
            });
        });
    };
    // Wait for the page to render (the view is created when the tab activates).
    auto* poll = new QTimer(this);
    auto* waited = new int(0);
    connect(poll, &QTimer::timeout, this, [this, poll, waited, tp, s, finish] {
        *waited += 250;
        WebView* v = tp ? tp->view() : nullptr;
        if (v && v->isReady() && v->title() == "Atlas smoke page") {
            poll->stop();
            poll->deleteLater();
            v->executeScript("document.querySelector('h1').textContent", [s, finish, waited](const QString& json) {
                s->check("navigation renders a page", com::decodeScriptResult(json).toString() == "Atlas smoke page",
                         QStringLiteral("after %1 ms").arg(*waited));
                delete waited;
                finish(true);
            });
            return;
        }
        if (*waited > 45000) {
            poll->stop();
            poll->deleteLater();
            s->check("navigation renders a page", false, QStringLiteral("no page after 45 s (view %1)").arg(v ? "created" : "missing"));
            delete waited;
            finish(false);
        }
    });
    poll->start(250);
}

} // namespace sb
