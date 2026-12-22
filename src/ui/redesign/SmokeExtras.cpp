// CI smoke test: toolbar layout at several widths and layouts, and the media controller with real <audio> pages.
// Runs inside the real AtlasBrowser-Redesign.exe on the Windows runner (see tests/smoke/run-smoke.ps1).
#include <QElapsedTimer>
#include "ui/MainWindow.h"
#include "core/WebView.h"
#include "core/ComUtil.h"
#include "ui/BrowserTab.h"
#include "ui/Controls.h"
#include "ui/QuickSwitcher.h"
#include "ui/redesign/MediaController.h"
#include "ui/redesign/ResourceIndicator.h"
#include <QApplication>
#include <QMenu>
#include <QDir>
#include <QFile>
#include <QScreen>
#include <QTemporaryDir>
#include <QTimer>

namespace sb {

static void shot(QWidget* w, const QString& dir, const QString& name) {
    if (dir.isEmpty() || !w) return;
    QScreen* sc = w->screen() ? w->screen() : QGuiApplication::primaryScreen();
    const QPixmap full = sc->grabWindow(0);              // crop in device pixels (the rect form was off when scaled)
    const qreal dpr = full.width() / qreal(sc->geometry().width());
    const QRect g = w->frameGeometry().translated(-sc->geometry().topLeft());
    full.copy(QRect(g.topLeft() * dpr, g.size() * dpr)).save(QDir(dir).filePath(name + ".png"));
}

static void settle(int rounds = 6) {
    for (int i = 0; i < rounds; ++i) { QCoreApplication::processEvents(QEventLoop::AllEvents, 50); }
}

// Visible header items must not overlap, must stay inside the header, and must not be narrower than they need.
static QString layoutProblems(QWidget* header, QWidget* ram) {
    QStringList issues;
    QList<QWidget*> vis;
    for (QObject* o : header->children()) {
        auto* w = qobject_cast<QWidget*>(o);
        if (!w || !w->isVisibleTo(header) || w->width() <= 0 || w->isWindow()) continue;
        vis << w;
    }
    auto name = [](QWidget* w) {
        return !w->objectName().isEmpty() ? w->objectName() : !w->accessibleName().isEmpty() ? w->accessibleName()
                                                                                              : QString::fromLatin1(w->metaObject()->className());
    };
    for (int i = 0; i < vis.size(); ++i) {
        const QRect a = vis[i]->geometry();
        if (a.left() < 0 || a.right() >= header->width() + 1) issues << name(vis[i]) + " outside the bar";
        for (int j = i + 1; j < vis.size(); ++j)
            if (a.adjusted(1, 1, -1, -1).intersects(vis[j]->geometry().adjusted(1, 1, -1, -1)))
                issues << name(vis[i]) + " overlaps " + name(vis[j]);
    }
    if (ram && ram->isVisibleTo(header) && ram->width() < ram->sizeHint().width())
        issues << QStringLiteral("memory indicator clipped (%1 < %2)").arg(ram->width()).arg(ram->sizeHint().width());
    return issues.join("; ");
}

void MainWindow::smokeToolbar(const SmokeCheck& check, const QString& shots, const QString& tag) {
    const bool wasMax = isMaximized();
    auto probe = [&](const QString& label) {
        QElapsedTimer anim;                 // let the 160 ms sidebar slide finish, so the shot shows the end state
        anim.start();
        while (m_sidebarAnim && m_sidebarAnim->state() == QAbstractAnimation::Running && anim.elapsed() < 1000)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
        settle();
        relayoutHeader();
        settle();
        const QString bad = layoutProblems(m_header, m_ramInd);
        QStringList more;
        for (int i : m_tbOverflow) more << m_tb[i].label;
        check(QStringLiteral("toolbar fits: %1").arg(label), bad.isEmpty(),
              bad.isEmpty() ? QStringLiteral("width %1, address bar %2 px, in More: %3%4")
                                  .arg(width()).arg(m_omnibox ? m_omnibox->width() : 0)
                                  .arg(more.isEmpty() ? QStringLiteral("nothing") : more.join(", "))
                                  .arg(m_ramInd && m_ramInd->isVisible() ? QStringLiteral(", memory \"%1\" fully shown").arg(m_ramInd->label())
                                                                         : QString())
                            : bad);
        shot(this, shots, tag + "-toolbar-" + QString(label).replace(' ', '-'));
    };
    showMaximized();
    probe("maximised");
    showNormal();
    for (int w : {1600, 1280, 1024, 860, 760}) {
        resize(w, 760);
        probe(QStringLiteral("%1 px").arg(w));
    }
    // ⋮ menu at the narrowest width: everything that didn't fit must be listed there.
    {
        QStringList listed;
        QTimer::singleShot(500, this, [&listed, shots, tag] {
            if (auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget())) {
                for (QAction* a : menu->actions()) if (!a->isSeparator()) listed << a->text();
                shot(menu, shots, tag + "-toolbar-more-menu");
                menu->close();
            }
        });
        openToolbarOverflow();
        QStringList missing;
        for (int i : m_tbOverflow) if (!m_tb[i].label.isEmpty() && !listed.join('|').contains(m_tb[i].label.left(3))) missing << m_tb[i].label;
        check("toolbar: ⋮ menu lists what doesn't fit", !listed.isEmpty() && missing.isEmpty(),
              QStringLiteral("menu: %1%2").arg(listed.join(", "), missing.isEmpty() ? QString() : QStringLiteral(" | missing: ") + missing.join(", ")));
    }
    resize(1280, 800);
    settle();
    if (m_ramInd && m_ramInd->isVisible()) {
        m_ramInd->openDetails(m_ramInd);
        settle();
        if (auto* pop = QApplication::activePopupWidget()) {
            shot(pop, shots, tag + "-ram-details");
            check("toolbar: RAM details open", pop->isVisible(), m_ramInd->summary());
            pop->close();
        }
    }
    resize(1024, 760);
    const bool rail = m_rail, drawer = m_drawer, top = m_topTabsMode;
    setRail(true);
    probe("compact sidebar 1024 px");
    setRail(rail);
    setSidebarDrawer(true);
    probe("hidden sidebar 1024 px");
    setSidebarDrawer(drawer);
    setTopTabs(true);
    probe("tabs on top 1024 px");
    setTopTabs(top);
    setZenMode(true);
    probe("Zen 1024 px");
    setZenMode(false);
    probe("after Zen 1024 px");
    if (wasMax) showMaximized(); else resize(1280, 800);
    settle();
}

// ---------------------------------------------------------------- media
namespace {
QString mediaPage(const QString& id) {
    // A real <audio> element with a generated 2 s tone, MediaSession metadata and next/previous handlers.
    return QStringLiteral(R"(<!doctype html><html><head><meta charset=utf-8><title>Media %1</title></head><body style="font:16px Segoe UI;padding:30px">
<h1>Media %1</h1><audio id=a loop></audio><script>
function tone(f){var sr=8000,n=sr*2,b=new ArrayBuffer(44+n*2),v=new DataView(b);function s(o,t){for(var i=0;i<t.length;i++)v.setUint8(o+i,t.charCodeAt(i));}
s(0,'RIFF');v.setUint32(4,36+n*2,true);s(8,'WAVEfmt ');v.setUint32(16,16,true);v.setUint16(20,1,true);v.setUint16(22,1,true);
v.setUint32(24,sr,true);v.setUint32(28,sr*2,true);v.setUint16(32,2,true);v.setUint16(34,16,true);s(36,'data');v.setUint32(40,n*2,true);
for(var i=0;i<n;i++)v.setInt16(44+i*2,Math.sin(2*Math.PI*f*i/sr)*3000,true);return URL.createObjectURL(new Blob([b],{type:'audio/wav'}));}
var a=document.getElementById('a');a.src=tone(%2);a.volume=0.05;
navigator.mediaSession.metadata=new MediaMetadata({title:'Atlas Test Track %1',artist:'Atlas CI'});
navigator.mediaSession.setActionHandler('nexttrack',function(){document.title='next %1';});
navigator.mediaSession.setActionHandler('previoustrack',function(){document.title='previous %1';});
window.__playErr='';a.play().catch(function(e){window.__playErr=String(e);a.muted=true;a.play().catch(function(e2){window.__playErr+=' | muted: '+e2;});});
</script></body></html>)").arg(id).arg(id == "A" ? 440 : 660);
}

void waitUntil(QObject* ctx, std::function<bool()> cond, int timeoutMs, std::function<void(bool, int)> done) {
    auto* t = new QTimer(ctx);
    auto* waited = new int(0);
    QObject::connect(t, &QTimer::timeout, ctx, [t, waited, cond, timeoutMs, done] {
        *waited += 200;
        const bool ok = cond();
        if (ok || *waited >= timeoutMs) { t->stop(); t->deleteLater(); const int w = *waited; delete waited; done(ok, w); }
    });
    t->start(200);
}
} // namespace

void MainWindow::smokeMedia(SmokeCheck check, QString shots, QString tag, std::function<void()> done) {
    smokeToolbar(check, shots, tag);                            // layout without media first
    auto* dir = new QTemporaryDir;
    for (const QString id : {"A", "B"}) {
        QFile f(dir->filePath("media" + id + ".html"));
        if (f.open(QIODevice::WriteOnly)) f.write(mediaPage(id).toUtf8());
    }
    auto* mc = m_mediaCtl;
    QPointer<BrowserTab> a = newTab(QUrl::fromLocalFile(dir->filePath("mediaA.html")), true);
    auto playing = [mc](BrowserTab* t) { const auto* s = t ? mc->session(t) : nullptr; return s && s->playing; };
    auto finish = [dir, done] { delete dir; done(); };
    waitUntil(this, [=] { return playing(a); }, 20000, [=](bool ok, int ms) {
        const auto* s = mc->session(a);
        check("media: a playing tab gets a session", ok, ok ? QStringLiteral("\"%1\" on %2 after %3 ms%4").arg(s->title, s->site).arg(ms)
                                                                    .arg(s->muted ? " (autoplay muted)" : "")
                                                         : QStringLiteral("no session after %1 ms").arg(ms));
        if (!ok) {                                           // say why: page state, play() error, media error
            if (a && a->view())
                a->view()->executeScript("JSON.stringify({err:window.__playErr,boot:!!window.__sbMedia,paused:document.getElementById('a').paused,"
                                         "ready:document.getElementById('a').readyState,mediaError:(document.getElementById('a').error||{}).code||0,"
                                         "state:window.__sbMedia?window.__sbMedia.state():null})",
                                         [check, finish](const QString& json) {
                                             check("media: page state when no session appeared", false, com::decodeScriptResult(json).toString());
                                             finish();
                                         });
            else finish();
            return;
        }
        QPointer<BrowserTab> b = newTab(QUrl::fromLocalFile(dir->filePath("mediaB.html")), true);
        waitUntil(this, [=] { return playing(b); }, 20000, [=](bool ok2, int) {
            check("media: two playing tabs are two sessions", ok2 && mc->sessions().size() == 2,
                  QStringLiteral("%1 sessions").arg(mc->sessions().size()));
            check("media: toolbar button shown", mc->button()->isVisible(), mc->button()->toolTip());
            relayoutHeader();
            settle();
            {
                const QString bad = layoutProblems(m_header, m_ramInd);
                check("toolbar fits with the media button", bad.isEmpty(), bad.isEmpty() ? QStringLiteral("width %1").arg(width()) : bad);
            }
            newTab(QUrl("about:blank"), true);                  // switch away from both
            QTimer::singleShot(1500, this, [=] {
                mc->refreshAll();
                QTimer::singleShot(900, this, [=] {
                    check("media: switching tabs keeps playback", playing(a) && playing(b), QStringLiteral("A %1, B %2")
                              .arg(playing(a) ? "playing" : "stopped", playing(b) ? "playing" : "stopped"));
                    mc->select(a);
                    mc->openPopover(mc->button());
                    QTimer::singleShot(700, this, [=] {
                        QWidget* pop = mc->popover();
                        const QRect win(mapToGlobal(QPoint(0, 0)), size());
                        const QRect card = pop ? pop->geometry().adjusted(14, 14, -14, -14) : QRect();
                        check("media: popover opens inside the window", pop && pop->isVisible() && win.contains(card),
                              pop ? QStringLiteral("card %1,%2 %3x%4 in window %5,%6 %7x%8").arg(card.x()).arg(card.y()).arg(card.width())
                                        .arg(card.height()).arg(win.x()).arg(win.y()).arg(win.width()).arg(win.height())
                                  : QStringLiteral("no popover"));
                        shot(this, shots, tag + "-media-popover");
                        if (pop) pop->hide();
                        mc->togglePlay(a);
                        waitUntil(this, [=] { return a && !playing(a); }, 5000, [=](bool paused, int) {
                            check("media: pause from the controller", paused, paused ? "paused" : "still playing");
                            mc->togglePlay(a);
                            waitUntil(this, [=] { return playing(a); }, 5000, [=](bool resumed, int) {
                                check("media: resume from the controller", resumed, resumed ? "playing" : "not resumed");
                                mc->next(a);
                                waitUntil(this, [=] { return a && a->title() == "next A"; }, 4000, [=](bool nx, int) {
                                    check("media: next track reaches the right tab", nx && b && b->title() != "next B",
                                          a ? a->title() : QStringLiteral("tab gone"));
                                    closeTab(a);
                                    QTimer::singleShot(600, this, [=] {
                                        check("media: closing the playing tab updates the controller",
                                              mc->sessions().size() == 1 && mc->current() == b.data(),
                                              QStringLiteral("%1 session(s) left").arg(mc->sessions().size()));
                                        closeTab(b);
                                        QTimer::singleShot(600, this, [=] {
                                            settle();
                                            check("media: button goes away with the last session",
                                                  !mc->hasSessions() && !mc->button()->isVisible(), "no sessions");
                                            finish();
                                        });
                                    });
                                });
                            });
                        });
                    });
                });
            });
        });
    });
}

} // namespace sb
