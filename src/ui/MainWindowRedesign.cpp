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
#include "ui/Modal.h"
#include "ui/QuickSwitcher.h"
#include "ui/Sidebar.h"
#include "ui/SplitView.h"
#include "ui/Theme.h"
#include "ui/design/Notifications.h"
#include "ui/redesign/DiagnosticsPanel.h"
#include "ui/redesign/LibraryWindow.h"
#include "ui/redesign/ModeSwitchDialog.h"
#include "ui/redesign/SetupFlow.h"
#include "ui/Dialogs.h"
#include "model/Workspace.h"
#include "core/ComUtil.h"
#include <QScreen>
#include <QImage>
#include <QDir>
#include <QStandardPaths>
#include <QFileInfo>
#include <QPointer>
#include <QFontDatabase>
#include <QFontInfo>
#include "ui/design/FitAudit.h"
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
#include <QLocale>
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
    initToolbar();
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
    registerRedesignCommands();
    // Download history: anything interrupted by a crash or a closed window is marked failed; old entries expire.
    if (!s_ephemeral) {
        Database::exec("UPDATE download_history SET state='failed' WHERE state IN ('in_progress','paused')");
        if (const int days = Database::setting("downloads.keepDays", 90).toInt(); days > 0)
            Database::exec("DELETE FROM download_history WHERE started<?", {QDateTime::currentDateTime().addDays(-days).toMSecsSinceEpoch()});
    }
    applyEditionPresentation();
    QTimer::singleShot(0, this, [] {
        if (s_processStartMs > 0)
            AdaptivePerformance::instance()->markStartupDone(double(QDateTime::currentMSecsSinceEpoch() - s_processStartMs));
    });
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
    if (lean && m_ai && !m_ai->property("open").toBool()) m_ai->unload();
    relayoutHeader();                    // the memory indicator's default differs per mode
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
    if (edition < 0) { openSettingsPage("mode"); return; }
    const auto outcome = ModeSwitchDialog::ask(Edition(edition), this);
    if (outcome == ModeSwitchDialog::RestartNow) restartAtlas();
    else if (outcome == ModeSwitchDialog::Later)
        m_notices->post({"mode", Notice::Restart, tr("Atlas restart required"),
                         tr("%1 starts the next time you open Atlas.").arg(EditionPolicy::displayName(Edition(edition))),
                         {Notice::Action{tr("Restart now"), true, [this] { restartAtlas(); }},
                          Notice::Action{tr("Later"), false, {}}}, 0, {}});
}


// ================================================================================ Library, diagnostics, sessions
void MainWindow::openLibrary(const QString& page) {
    if (auto* lib = qobject_cast<LibraryWindow*>(m_library.data())) {
        lib->showPage(page);
        lib->show();
        lib->raise();
        lib->activateWindow();
        return;
    }
    auto* lib = new LibraryWindow(this);
    lib->currentPage = [this] { return m_active ? qMakePair(m_active->title(), m_active->url()) : qMakePair(QString(), QUrl()); };
    connect(lib, &LibraryWindow::openUrl, this, [this](const QUrl& u, bool bg) { if (u.isValid()) newTab(u, !bg); });
    connect(lib, &LibraryWindow::saveSessionRequested, this, &MainWindow::saveNamedSession);
    connect(lib, &LibraryWindow::restoreSession, this, [this](const QJsonArray& tabs, const QString& name) {
        int n = 0;
        for (const auto& t : tabs) {
            const QUrl u(t.toObject().value("url").toString());
            if (u.isValid() && !u.isEmpty()) { newTab(u, false); ++n; }
        }
        toast(tr("Reopened %n tab(s) from \u201C%1\u201D", "", n).arg(name));
    });
    m_library = lib;
    lib->showPage(page);
    const QRect g = contentGlobalRect();
    lib->move(g.center() - QPoint(lib->width() / 2, lib->height() / 2));
    lib->show();
}

void MainWindow::saveNamedSession(const QString& name) {
    const QString space = Workspace::instance()->currentSpace().id;
    QJsonArray tabs;
    for (auto* t : m_tabs) {
        if (t->spaceId() != space) continue;
        const QUrl u = t->url();
        if (u.isEmpty() || u.scheme() == "about") continue;
        tabs.append(QJsonObject{{"url", u.toString()}, {"title", t->title()}});
    }
    Database::exec("INSERT INTO saved_sessions(id,name,space_id,tabs_json,created) VALUES(?,?,?,?,?)",
                   {Database::newId(), name, space, QString::fromUtf8(QJsonDocument(tabs).toJson(QJsonDocument::Compact)),
                    QDateTime::currentMSecsSinceEpoch()});
    toast(tr("Saved %n tab(s) as \u201C%1\u201D", "", int(tabs.size())).arg(name));
}

void MainWindow::openDiagnostics() {
    if (!EditionManager::instance()->allows(Feature::ResourceDiagnostics)) {
        m_notices->post({"diag", Notice::Info, tr("Diagnostics are part of Atlas Premium"),
                         tr("Settings > Performance shows the essentials in every mode."), {}, 6000, {}});
        return;
    }
    if (m_diag) { m_diag->show(); m_diag->raise(); m_diag->activateWindow(); return; }
    auto* d = new DiagnosticsPanel(this);
    d->freeMemory = [this] {
        optimiseNow({int(PerfPolicy::Recommendation::SleepInactiveTabs)});
        applyMinorPerf({int(PerfPolicy::Minor::TrimInterfaceCaches)});
        applyMinorPerf({});
    };
    m_diag = d;
    const QRect g = contentGlobalRect();
    d->move(g.center() - QPoint(d->width() / 2, d->height() / 2));
    d->show();
}

void MainWindow::openSettingsPage(const QString& page) {
    m_settingsPage = page;
    openSettings();
}

// ================================================================================ Atlas Intelligence
// Puts page text or the selection into the assistant's message box. Nothing is sent: the user reads it and presses send.
void MainWindow::intelligenceAction(const QString& action) {
    WebView* v = activeView();
    if (!v) { toast(tr("Open a page first")); return; }
    if (!Database::setting("ai.pageContext", false).toBool()) {
        Notice n{"ai-consent", Notice::Info, tr("Let Atlas Intelligence read this page?"),
                 tr("Atlas copies the page text or your selection into your assistant's message box. Nothing is sent until you "
                    "press send. You can turn this off in Settings > Atlas Intelligence."), {}, 0, {}};
        n.actions << Notice::Action{tr("Allow"), true, [this, action] {
            Database::setSetting("ai.pageContext", true);
            intelligenceAction(action);
        }};
        n.actions << Notice::Action{tr("Not now"), false, {}};
        m_notices->post(n);
        return;
    }
    const QString js = QStringLiteral(
        "(function(){var s=String(window.getSelection?getSelection():'').trim();"
        "return JSON.stringify({sel:s.slice(0,6000),title:document.title,url:location.href,"
        "text:(document.body?document.body.innerText:'').replace(/\\n{3,}/g,'\\n\\n').slice(0,8000)});})()");
    QPointer<MainWindow> self(this);
    v->executeScript(js, [self, action](const QString& json) {
        if (!self) return;
        const QJsonObject o = QJsonDocument::fromJson(com::decodeScriptResult(json).toString().toUtf8()).object();
        QString prompt;
        if (action == "explain") {
            const QString sel = o.value("sel").toString();
            if (sel.isEmpty()) { self->toast(self->tr("Select some text on the page first")); return; }
            prompt = self->tr("Explain this in simple terms:") + "\n\n" + sel;
        } else {
            const QString text = o.value("text").toString();
            if (text.trimmed().isEmpty()) { self->toast(self->tr("This page has no text to summarise")); return; }
            prompt = self->tr("Summarise this page in a few short bullet points.") + "\n\n" + o.value("title").toString() + "\n"
                     + o.value("url").toString() + "\n\n" + text;
        }
        if (!self->m_ai || !self->m_ai->property("open").toBool()) self->toggleAiPanel();
        // Fill the assistant's input once its page is ready (textarea or contenteditable). Never presses send.
        const QString arg = QString::fromUtf8(QJsonDocument(QJsonArray{prompt}).toJson(QJsonDocument::Compact));
        const QString fill = QStringLiteral(
            "(function(t){var e=document.querySelector('textarea,[contenteditable=\"true\"]');if(!e)return false;e.focus();"
            "if(e.tagName==='TEXTAREA'){var d=Object.getOwnPropertyDescriptor(HTMLTextAreaElement.prototype,'value');"
            "d.set.call(e,t);e.dispatchEvent(new Event('input',{bubbles:true}));}"
            "else{document.execCommand('selectAll',false,null);document.execCommand('insertText',false,t);}return true;})(%1[0])").arg(arg);
        auto* tries = new int(0);
        auto* timer = new QTimer(self);
        QObject::connect(timer, &QTimer::timeout, self, [self, timer, tries, fill] {
            if (!self || ++*tries > 40) { timer->deleteLater(); delete tries; return; }
            WebView* ai = self->m_ai ? self->m_ai->view() : nullptr;
            if (!ai || !ai->isReady()) return;
            timer->stop();
            ai->executeScript(fill, [self, timer, tries](const QString& r) {
                if (com::decodeScriptResult(r).toBool()) {
                    if (self) self->toast(self->tr("Ready in Atlas Intelligence. Review it, then press send."));
                    timer->deleteLater();
                    delete tries;
                } else if (self) {
                    timer->start();        // the assistant's page is still loading its editor
                }
            });
        });
        timer->start(500);
    });
}

// ================================================================================ Ctrl+K commands
void MainWindow::registerRedesignCommands() {
    auto* em = EditionManager::instance();
    const auto K = [](int k) { return QKeySequence(k); };
    addCommand("library", tr("Library"), {"library", "bookmarks", "manage bookmarks"}, K(Qt::CTRL | Qt::SHIFT | Qt::Key_O),
               [this](const QString&) { openLibrary("bookmarks"); });
    addCommand("history-page", tr("History"), {"history", "visited"}, K(Qt::CTRL | Qt::Key_H), [this](const QString&) { openLibrary("history"); });
    addCommand("download-list", tr("All Downloads"), {"downloads list", "download history", "all downloads"}, {},
               [this](const QString&) { openLibrary("downloads"); });
    addCommand("notes", tr("Notes"), {"notes", "note", "write"}, {}, [this](const QString&) { openLibrary("notes"); });
    addCommand("sessions", tr("Saved Sessions"), {"sessions", "session", "restore session"}, {}, [this](const QString&) { openLibrary("sessions"); });
    addCommand("save-session", tr("Save Current Tabs as Session…"), {"save session", "save tabs"}, {}, [this](const QString&) {
        bool ok = false;
        const QString n = CustomModalDialog::getText(this, tr("Save session"), tr("Name"),
                                                     QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat), &ok, tr("Save"));
        if (ok && !n.trimmed().isEmpty()) saveNamedSession(n.trimmed());
    });
    if (em->allows(Feature::BookmarkCollections))
        addCommand("collections", tr("Collections"), {"collections", "collection", "research"}, {}, [this](const QString&) { openLibrary("collections"); });
    addCommand("ai-summarise", tr("Summarise Page with Atlas Intelligence"), {"summarise", "summarize", "tldr", "ai summary"}, {},
               [this](const QString&) { intelligenceAction("summarise"); });
    addCommand("ai-explain", tr("Explain Selection with Atlas Intelligence"), {"explain", "explain selection"}, {},
               [this](const QString&) { intelligenceAction("explain"); });
    addCommand("lean-mode", tr("Toggle Lean Mode"), {"lean", "lean mode", "save memory", "performance"}, {}, [](const QString&) {
        auto* em = EditionManager::instance();
        if (em->is(Edition::Minimal)) em->setMinimalLean(!em->minimalLean()); else em->setLeanOption(!em->leanOption());
    });
    addCommand("check-updates", tr("Check for Updates"), {"update", "updates", "version"}, {}, [this](const QString&) { m_updates->checkNow(true); });
    if (em->allows(Feature::ResourceDiagnostics))
        addCommand("diagnostics", tr("Diagnostics"), {"diagnostics", "memory", "cpu", "resources"}, {}, [this](const QString&) { openDiagnostics(); });
    for (Edition e : {Edition::Minimal, Edition::Balanced, Edition::Premium}) {
        if (e == em->edition()) continue;
        addCommand("mode-" + EditionPolicy::id(e), tr("Switch to %1").arg(EditionPolicy::displayName(e)),
                   {"mode", "switch mode", EditionPolicy::id(e), EditionPolicy::displayName(e).toLower()}, {},
                   [this, e](const QString&) { requestEditionSwitch(int(e)); });
    }
    // Every Settings page is one Ctrl+K search away ("settings appearance", "privacy", ...).
    const QList<QPair<QString, QString>> pages{
        {"mode", tr("Atlas Mode")}, {"appearance", tr("Appearance")}, {"privacy", tr("Privacy & Security")},
        {"extensions", tr("Extensions")}, {"downloads", tr("Downloads")}, {"performance", tr("Performance")},
        {"intelligence", tr("Atlas Intelligence")}, {"shortcuts", tr("Keyboard Shortcuts")}, {"data", tr("Backup & Reset")},
        {"updates", tr("Updates")}, {"spaces", tr("Spaces & Profiles")}, {"search", tr("Search Engines")},
        {"toolbar", tr("Toolbar")}};
    for (const auto& [key, name] : pages)
        addCommand("settings-" + key, tr("Settings: %1").arg(name), {"settings " + name.toLower(), name.toLower()}, {},
                   [this, key](const QString&) { openSettingsPage(key); });
}

// ================================================================================ smoke test (CI)
namespace {
struct Smoke {
    QJsonArray checks;
    QString report, shots, edition;
    // Every check is written at once (and named in the crash record), so a crash still leaves the report up to it.
    void check(const QString& name, bool ok, const QString& detail) {
        checks.append(QJsonObject{{"name", name}, {"ok", ok}, {"detail", detail}});
        Diagnostics::setContext("smokeStep", name.left(80));
        QFile out(report);
        if (!report.isEmpty() && out.open(QIODevice::WriteOnly))
            out.write(QJsonDocument(QJsonObject{{"checks", checks}, {"finished", false}}).toJson(QJsonDocument::Indented));
    }
};
}

static void shoot(QWidget* w, const QString& dir, const QString& name) {
    if (dir.isEmpty() || !w) return;
    QScreen* sc = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
    // Grab the whole screen and crop in device pixels: grabWindow's rectangle was off at 125% / 150% scaling.
    const QPixmap full = sc->grabWindow(0);
    const qreal dpr = full.width() / qreal(sc->geometry().width());
    const QRect g = w->frameGeometry().translated(-sc->geometry().topLeft());
    full.copy(QRect(g.topLeft() * dpr, g.size() * dpr)).save(QDir(dir).filePath(name + ".png"));
}

void MainWindow::runSmokeTest(const QString& reportPath) {
    auto* s = new Smoke;
    s->report = reportPath;
    s->shots = s_smokeShotsDir;
    s->edition = EditionPolicy::id(EditionManager::instance()->edition());
    const QString tag = "smoke-" + (s_smokeLabel.isEmpty() ? s->edition : s_smokeLabel);
    QElapsedTimer* clock = new QElapsedTimer;
    clock->start();

    s->check("edition", true, s->edition);
    const auto& mig = Database::migrationReport();
    s->check("database schema", mig.ok && Migrations::currentVersion(Database::db()) == Migrations::latestVersion(),
             QStringLiteral("v%1 -> v%2 (latest %3) %4").arg(mig.from).arg(Migrations::currentVersion(Database::db()))
                 .arg(Migrations::latestVersion()).arg(mig.error));
    s->check("shared data folder", QFile::exists(Paths::dataRoot() + "/browser.db"), Paths::dataRoot());
    s->check("startup to first window", true, QStringLiteral("%1 ms from process creation to the window shown").arg(QDateTime::currentMSecsSinceEpoch() - s_processStartMs));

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
        if (m_omnibox && m_omnibox->hasFocus() && m_active) m_active->setFocus();   // the idle address bar, as people see it
        QCoreApplication::processEvents();
        shoot(this, s->shots, tag + "-browser");
        // The page follows the card's rounded corners: the web view's top-left screen pixel is the canvas, not the page.
        if (m_active && m_active->view()) {
            WebView* v = m_active->view();
            QScreen* scr = v->screen();
            const QImage img = scr->grabWindow(0).toImage();
            const QPoint o = v->mapToGlobal(QPoint(0, 0)) - scr->geometry().topLeft();
            const qreal dpr = scr->devicePixelRatio();
            // The page's first column and first row, on screen only: at 125/150% the 1044 px window is taller than the
            // 1024x768 runner screen, so its top edge (and the old corner sample) can sit above the screen.
            const int x0 = int(o.x() * dpr), y0 = int(o.y() * dpr), x1 = int((o.x() + v->width()) * dpr), y1 = int((o.y() + v->height()) * dpr);
            QStringList black;
            int seen = 0;
            for (int i = 1; i < 10; ++i) {
                const QPoint left(x0, y0 + (y1 - y0) * i / 10), top(x0 + (x1 - x0) * i / 10, y0);
                for (const QPoint& pt : {left, top}) {
                    if (!img.rect().contains(pt)) continue;
                    ++seen;
                    if (img.pixelColor(pt).value() <= 60) black << QStringLiteral("%1,%2").arg(pt.x()).arg(pt.y());
                }
            }
            s->check("page: edge is never unpainted black", seen >= 5 && black.isEmpty(),   // the seam of RELIABILITY.md 9
                     QStringLiteral("%1 edge pixels on screen, black at: %2").arg(seen).arg(black.isEmpty() ? QStringLiteral("none") : black.join(' ')));
        }
        // FitAudit over the browser window (labels, buttons and field hints) with a page open.
        s->check("browser: no cut or hidden text", FitAudit::cutText(this, 8).isEmpty(), FitAudit::cutText(this, 8).join(" | "));
        // New Tab
        newTab();
        QTimer::singleShot(900, this, [this, s, tmp, clock, tag] {
            if (m_omnibox && m_omnibox->hasFocus() && m_active) m_active->setFocus();
            QCoreApplication::processEvents();
            shoot(this, s->shots, tag + "-newtab");
            // Command palette with a site shortcut
            m_palette->open("@gh atlas");
            QTimer::singleShot(700, this, [this, s, tmp, clock, tag] {
                shoot(this, s->shots, tag + "-palette");
                m_palette->hide();
                // A performance notice, as users would see it
                offerOptimisation(tr("Your PC is running low on free memory."),
                                  {int(PerfPolicy::Recommendation::SleepInactiveTabs), int(PerfPolicy::Recommendation::EnableLean)});
                QTimer::singleShot(700, this, [this, s, tmp, clock, tag] {
                    shoot(this, s->shots, tag + "-notice");
                    // The notice a user saw cut off (two-line title, wrapped body, buttons): every text and button
                    // fully inside its card, nothing overlapping, at several window sizes.
                    {
                        const QSize was = size();
                        QStringList res;
                        bool ok = true;
                        for (const QSize sz : {QSize(1280, 800), QSize(900, 640), QSize(640, 520), QSize(480, 420)}) {
                            resize(sz);
                            QElapsedTimer t; t.start();
                            while (t.elapsed() < 250) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                            const auto cards = m_notices->visibleCards();
                            QString r = cards.isEmpty() ? QStringLiteral("not shown") : cards.first()->clipReport();
                            if (!r.isEmpty()) ok = false;
                            res << QStringLiteral("%1x%2: %3").arg(sz.width()).arg(sz.height()).arg(r.isEmpty() ? QStringLiteral("fits") : r);
                            if (sz.width() == 480) shoot(this, s->shots, tag + "-notice-narrow");
                        }
                        resize(was);
                        s->check("notice: text never cut by the title or the buttons", ok, res.join(" | "));
                    }
                    m_notices->dismiss("perf");
                    // Review captures: the New Tab in dark, and split view (New Tab beside the smoke page).
                    {
                        auto settleMs = [](int ms) {
                            QElapsedTimer t; t.start();
                            while (t.elapsed() < ms) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                        };
                        auto* th = Theme::instance();
                        const Theme::Mode prev = th->mode();
                        th->setMode(Theme::Mode::Dark);
                        settleMs(500);
                        shoot(this, s->shots, tag + "-newtab-dark");
                        th->setMode(prev);
                        settleMs(400);
                        BrowserTab* page = nullptr;
                        for (auto* t : currentTabs()) if (t != m_active && !t->isBlank()) { page = t; break; }
                        if (page) {
                            splitAdd(page);
                            settleMs(900);
                            shoot(this, s->shots, tag + "-split");
                            s->check("split: no cut or hidden text (New Tab hint included)", FitAudit::cutText(this, 8).isEmpty(),
                                     FitAudit::cutText(this, 8).join(" | "));
                            auto* sv = splitFor(m_active ? m_active->spaceId() : QString());
                            s->check("split view opens", sv != nullptr, page->title());
                            // The active pane's outline is drawn whole, in the accent, from the real screen pixels:
                            // top, bottom, left and right edges sampled every 6 px between the rounded corners.
                            auto ringWhole = [&](QString* why) {
                                QWidget* f = sv && sv->focusedTab() ? sv->focusedTab()->parentWidget() : nullptr;
                                if (!f) { *why = "no pane"; return false; }
                                QScreen* scr = f->screen();
                                const qreal dpr = scr->devicePixelRatio();
                                const QImage img = scr->grabWindow(0).toImage();
                                const QPoint o = f->mapToGlobal(QPoint(0, 0)) - scr->geometry().topLeft();
                                const QColor acc = Theme::instance()->accent();
                                auto onRing = [&](int x, int y) {   // logical point on the edge; either device row/column
                                    for (int d = -4; d < 6; ++d) for (int e = -4; e < 6; ++e) {   // the outline sits 0.75 px in; fractional scales shift the mapping
                                        const int px = int((o.x() + x) * dpr) + (x > 2 ? -d : d), py = int((o.y() + y) * dpr) + (y > 2 ? -e : e);
                                        if (px < 0 || py < 0 || px >= img.width() || py >= img.height()) continue;
                                        const QColor c = img.pixelColor(px, py);
                                        if (std::abs(c.red() - acc.red()) + std::abs(c.green() - acc.green())
                                            + std::abs(c.blue() - acc.blue()) < 90) return true;
                                    }
                                    return false;
                                };
                                const int w = f->width() - 1, h = f->height() - 1;
                                int miss = 0, all = 0;
                                auto test = [&](int x, int y) {   // the runner's screen is small: skip points past its edge
                                    const int px = int((o.x() + x) * dpr), py = int((o.y() + y) * dpr);
                                    if (px < 0 || py < 0 || px + 1 >= img.width() || py + 1 >= img.height()) return;
                                    ++all;
                                    miss += !onRing(x, y);
                                };
                                for (int x = 14; x < w - 14; x += 6) { test(x, 0); test(x, h - 1); }
                                for (int y = 14; y < h - 14; y += 6) { test(0, y); test(w - 1, y); }
                                *why = QString("%1 of %2 on-screen edge points off-accent, pane %3x%4").arg(miss).arg(all).arg(w + 1).arg(h + 1);
                                return miss == 0 && all >= 40;
                            };
                            QString why;
                            s->check("split: active pane outline is whole and in the accent", ringWhole(&why), why);
                            if (sv) for (auto* t : sv->tabs()) if (t != sv->focusedTab()) { sv->setFocusedTab(t); break; }
                            settleMs(400);
                            shoot(this, s->shots, tag + "-split-other");
                            s->check("split: outline follows the other pane", ringWhole(&why), why);
                            th->setMode(Theme::Mode::Dark);
                            settleMs(600);
                            shoot(this, s->shots, tag + "-split-dark");
                            s->check("split: outline whole in dark", ringWhole(&why), why);
                            th->setMode(prev);
                            settleMs(400);
                            unsplit();
                            settleMs(400);
                        }
                    }
                    // Redesigned windows build and render in this mode: Settings, Library, Diagnostics (Premium), setup flow.
                    {
                        SettingsDialog d(this);
                        d.openPage("mode");
                        d.show();
                        QCoreApplication::processEvents();
                        shoot(&d, s->shots, tag + "-settings-mode");
                        d.openPage("appearance");
                        QCoreApplication::processEvents();
                        shoot(&d, s->shots, tag + "-settings-appearance");
                        // Every label on every page fits, measured in the font in use, at the size the user had
                        // (about 1000 px) and at a small one (the window keeps to its pages' measured minimum).
                        QStringList cut;
                        d.openPage("mode");   // as first shown, before any resize (the user's case)
                        QCoreApplication::processEvents();
                        for (const QString& c : FitAudit::cutText(&d, 4)) cut << QStringLiteral("mode as shown %1px: %2").arg(d.width()).arg(c);
                        for (const QSize sz : {QSize(1000, 720), QSize(820, 560)}) {
                            d.resize(sz);
                            for (const char* key : {"general", "mode", "appearance", "toolbar", "search", "privacy", "spaces",
                                                    "extensions", "downloads", "performance", "intelligence", "shortcuts",
                                                    "import", "data", "updates"}) {
                                d.openPage(key);
                                QCoreApplication::processEvents();
                                for (const QString& c : FitAudit::cutText(&d, 4))
                                    if (cut.size() < 16) cut << QStringLiteral("%1@%2x%3: %4").arg(key).arg(d.width()).arg(d.height()).arg(c);
                            }
                        }
                        s->check("settings: no cut or hidden text on any page (2 sizes)", cut.isEmpty(), cut.join(" | "));
                        d.close();
                        const QFontInfo fi(Theme::instance()->uiFont(13));
                        const bool shipsMiSans = QDir(QCoreApplication::applicationDirPath() + "/fonts").exists();
                        s->check("font: interface text is MiSans when the build carries it",
                                 !shipsMiSans || fi.family().startsWith("MiSans"),
                                 fi.family() + " | MiSans styles: " + QFontDatabase::styles("MiSans").join(",")
                                     + " | families: " + QFontDatabase::families().filter("MiSans").join(","));
                        s->check("settings window builds (all pages)", true, "mode + appearance shown");
                    }
                    openLibrary("downloads");
                    QCoreApplication::processEvents();
                    shoot(m_library, s->shots, tag + "-library");
                    if (m_library) m_library->close();
                    s->check("library window opens", true, "downloads page");
                    if (EditionManager::instance()->allows(Feature::ResourceDiagnostics)) {
                        openDiagnostics();
                        QCoreApplication::processEvents();
                        shoot(m_diag, s->shots, tag + "-diagnostics");
                        s->check("diagnostics panel opens", bool(m_diag), "premium only");
                        if (m_diag) m_diag->close();
                    }
                    {
                        SetupFlow flow(SetupFlow::Purpose::FirstRun, this);
                        flow.show();
                        for (int i = 0; i < flow.pageCount(); ++i) {
                            flow.showPageForTest(i);
                            if (!flow.isVisible()) break;              // Personalise is Premium-only: the flow ends
                            QCoreApplication::processEvents();
                            shoot(&flow, s->shots, tag + QStringLiteral("-setup-%1").arg(i));
                        }
                        flow.close();
                        s->check("setup flow renders every page", true, QStringLiteral("%1 pages").arg(flow.pageCount()));
                    }
                    auto chk = [s](const QString& n, bool ok, const QString& d) { s->check(n, ok, d); };
                    smokePerf(chk, [this, s, tmp, clock, chk, tag] {
                    smokeFeel(chk, [this, s, tmp, clock, chk, tag] {
                    smokeLoad(chk, [this, s, tmp, clock, chk, tag] {
                    smokeTabs(chk, [this, s, tmp, clock, chk, tag] {
                    // Record Performance: a short recording with a page load and a tab switch in it writes one
                    // readable file with the computer, graphics, loads and switches, and no page addresses.
                    m_perfRecordMs = 6000;
                    const QDateTime recStart = QDateTime::currentDateTime().addSecs(-60);
                    recordPerformance();
                    QPointer<BrowserTab> back = m_active;
                    openUrl(QUrl(QStringLiteral("data:text/html,<title>rec</title><p>recording</p>")), true);
                    QTimer::singleShot(2500, this, [this, back] { if (back) activateTab(back); });
                    QTimer::singleShot(11000, this, [this, s, tmp, clock, chk, tag, recStart] {
                        const QDir desk(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
                        QString text;
                        for (const QFileInfo& fi : desk.entryInfoList({QStringLiteral("Atlas performance *.txt")}, QDir::Files, QDir::Time))
                            if (fi.lastModified() >= recStart) { QFile f(fi.filePath()); if (f.open(QIODevice::ReadOnly)) text = QString::fromUtf8(f.readAll()); f.close(); QFile::remove(fi.filePath()); break; }
                        const bool parts = text.contains("COMPUTER") && text.contains("Graphics for pages") && text.contains("Extensions on")
                                           && !text.contains("PAGE LOADS (0)") && !text.contains("TAB SWITCHES (0)");
                        const bool privateOk = !text.contains("http") && !text.contains("data:") && !text.contains("file:");
                        chk("record performance: one readable file with loads, switches, graphics, no addresses", parts && privateOk,
                            text.isEmpty() ? QStringLiteral("no file on the Desktop") : text.left(900).replace('\n', " | "));
                    smokeMedia(chk, s->shots, tag, [this, s, tmp, clock] {
                        // Real resource figures for this mode: one fresh sample with a page and a New Tab open.
                        AdaptivePerformance::instance()->sampleNow();
                        const auto sample = AdaptivePerformance::instance()->last();
                        s->check("resource sampling (Atlas vs engine)", sample.sysTotalMb > 0 && sample.atlasMb > 0,
                                 QStringLiteral("atlas %1 MB, engine %2 MB, cpu %3%, avail %4/%5 MB, tabs %6/%7 awake")
                                     .arg(sample.atlasMb).arg(sample.engineMb).arg(QString::number(sample.cpuPercent, 'f', 1))
                                     .arg(sample.sysAvailMb).arg(sample.sysTotalMb).arg(sample.awakeTabs).arg(sample.openTabs));
                        int failed = 0;
                        for (const auto& c : s->checks) if (!c.toObject().value("ok").toBool()) ++failed;
                        QFile out(s->report);
                        if (out.open(QIODevice::WriteOnly))
                            out.write(QJsonDocument(QJsonObject{{"checks", s->checks}, {"elapsedMs", qint64(clock->elapsed())},
                                                                {"finished", true}})
                                          .toJson(QJsonDocument::Indented));
                        delete tmp;
                        delete clock;
                        delete s;
                        qApp->exit(failed ? 1 : 0);
                    });
                    });
                    });
                    });
                    });
                    });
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
