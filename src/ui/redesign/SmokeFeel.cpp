// How Atlas feels, measured inside the real app: UI-thread frame times while a person would resize the window, drag
// and toggle the sidebar, switch tabs and Spaces, open Ctrl+K and type in it, and open popovers. Each interaction is
// driven at display rate (every 16 ms) and FrameProbe records every stretch of UI work between idle moments.
//
// What this can't see: the page's own scrolling and video run in WebView2's processes and its GPU compositor, and the
// CI runner renders without a real GPU. The in-app recorder (Settings › Performance) runs the same probe on a real PC.
#include "ui/MainWindow.h"
#include "model/Workspace.h"
#include "perf/FrameProbe.h"
#include "ui/BrowserTab.h"
#include "ui/QuickSwitcher.h"
#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPointer>
#include <QTimer>
#include <memory>

namespace sb {

namespace {
// Runs step(0..n-1) every `ms` milliseconds, then `then`.
void runSteps(QObject* ctx, int n, int ms, std::function<void(int)> step, std::function<void()> then) {
    auto i = std::make_shared<int>(0);
    auto* t = new QTimer(ctx);
    t->setInterval(ms);
    QObject::connect(t, &QTimer::timeout, ctx, [t, i, n, step, then] {
        if (*i >= n) { t->stop(); t->deleteLater(); then(); return; }
        step((*i)++);
    });
    t->start();
}

void typeInto(QWidget* w, QChar c) {
    if (!w) return;
    const int key = c.isLetter() ? Qt::Key_A + (c.toUpper().unicode() - 'A') : c == '.' ? Qt::Key_Period : c == '/' ? Qt::Key_Slash : Qt::Key_Space;
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, QString(c));
    QKeyEvent release(QEvent::KeyRelease, key, Qt::NoModifier, QString(c));
    QCoreApplication::sendEvent(w, &press);
    QCoreApplication::sendEvent(w, &release);
}
} // namespace

void MainWindow::smokeFeel(SmokeCheck check, std::function<void()> done) {
    auto probe = std::make_shared<FrameProbe>();
    QPointer<MainWindow> self(this);
    auto report = [check, probe](const QString& label, const QString& what) {
        const FrameProbe::Stats s = probe->stats(label);
        // Reported, not a gate yet: the runner has no real GPU, so these are the UI thread's share of each frame.
        check(QStringLiteral("feel: %1").arg(what), s.spans > 0, probe->summary(label));
    };
    showNormal();
    resize(1400, 880);
    // Six tabs to switch between.
    while (currentTabs().size() < 6) newTab(QUrl(QStringLiteral("about:blank")), true);
    probe->start();

    auto stage = std::make_shared<std::function<void(int)>>();
    *stage = [=](int n) {
        if (!self) return;
        auto next = [stage, n] { QTimer::singleShot(400, [stage, n] { (*stage)(n + 1); }); };
        switch (n) {
        case 0: {   // window resize: 1400 -> 900 -> 1400 px wide, 2 x 60 frames
            probe->mark("resize");
            runSteps(this, 120, 16, [this](int i) {
                const int w = i < 60 ? 1400 - i * 500 / 60 : 900 + (i - 60) * 500 / 60;
                resize(w, 880 - (i < 60 ? i : 120 - i) * 2);
            }, [=] { report("resize", "window resize, 120 frames"); next(); });
            break;
        }
        case 1: {   // sidebar width drag, the way the grip does it
            probe->mark("sidebar-drag");
            const int from = m_sidebar->width();
            runSteps(this, 120, 16, [this, from](int i) {
                const int target = i < 60 ? from - i * (from - 60) / 60 : 60 + (i - 60) * (from - 60) / 60;
                dragSidebarTo(target);
            }, [=] { endSidebarDrag(); report("sidebar-drag", "sidebar drag, 120 frames"); next(); });
            break;
        }
        case 2: {   // Ctrl+S twice (hide and show, animated)
            probe->mark("sidebar-toggle");
            setSidebarDrawer(true);
            QTimer::singleShot(450, this, [=] {
                setSidebarDrawer(false);
                QTimer::singleShot(450, this, [=] { report("sidebar-toggle", "sidebar hide and show (Ctrl+S)"); next(); });
            });
            break;
        }
        case 3: {   // tab switching
            probe->mark("tab-switch");
            runSteps(this, 24, 120, [this](int i) {
                const auto tabs = currentTabs();
                if (!tabs.isEmpty()) activateTab(tabs.at(i % tabs.size()));
            }, [=] { report("tab-switch", "switching tabs, 24 times"); next(); });
            break;
        }
        case 4: {   // Space switching
            probe->mark("space-switch");
            const auto spaces = Workspace::instance()->spaces();
            const QString home = Workspace::instance()->currentSpaceId();
            if (spaces.size() < 2) { check("feel: switching Spaces", true, "only one Space"); next(); break; }
            runSteps(this, 6, 300, [this, spaces](int i) { switchSpace(spaces.at(i % spaces.size()).id); },
                     [=] { switchSpace(home); report("space-switch", "switching Spaces, 6 times"); next(); });
            break;
        }
        case 5: {   // Ctrl+K open and close
            probe->mark("palette");
            runSteps(this, 10, 250, [this](int i) {
                if (i % 2 == 0) m_palette->open(); else closeTransient();
            }, [=] { report("palette", "Ctrl+K open and close, 5 times"); next(); });
            break;
        }
        case 6: {   // typing in Ctrl+K
            m_palette->open();
            probe->mark("typing");
            const QString text = QStringLiteral("github.com/atlas browser");
            QLineEdit* edit = m_palette ? m_palette->findChild<QLineEdit*>() : nullptr;
            runSteps(this, text.size(), 45, [edit, text](int i) { typeInto(edit, text.at(i)); },
                     [=] { report("typing", "typing 24 characters in Ctrl+K"); closeTransient(); next(); });
            break;
        }
        case 7: {   // bookmarks popover open / close
            probe->mark("popover");
            runSteps(this, 8, 300, [this](int) { toggleBookmarks(); },
                     [=] { report("popover", "bookmarks popover open and close, 4 times"); closeTransient(); next(); });
            break;
        }
        default:
            probe->stop();
            report("all", "whole run");
            resize(1040, 680);
            done();
            return;
        }
    };
    QTimer::singleShot(800, this, [stage] { (*stage)(0); });
}

} // namespace sb
