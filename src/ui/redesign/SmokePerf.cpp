// CI performance profile of the real AtlasBrowser-Redesign.exe: startup phases, idle wake-ups (who wakes the UI thread
// and how often), CPU use idle / minimised / while pages load, and the WebView2 processes running in the background.
// Numbers come from the process itself (GetProcessTimes, WebView2's process list, Qt's own event delivery).
#include "ui/MainWindow.h"
#include "core/Engine.h"
#include "perf/AdaptivePerformance.h"
#include "ui/BrowserTab.h"
#include <QApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QTimerEvent>
#include <algorithm>
#include <memory>
#include <windows.h>

namespace sb {

namespace {
// Counts timer events by receiver class while installed on the application.
class WakeCounter : public QObject {
public:
    QHash<QString, int> byClass;
    int total = 0;
    bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::Timer) {
            ++total;
            QString name = QString::fromLatin1(o->metaObject()->className());
            if (o->parent()) name += " in " + QString::fromLatin1(o->parent()->metaObject()->className());
            byClass[name] += 1;
        }
        return false;
    }
    QString top(int n, double seconds) const {
        QList<QPair<int, QString>> v;
        for (auto it = byClass.cbegin(); it != byClass.cend(); ++it) v << qMakePair(it.value(), it.key());
        std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
        QStringList out;
        for (int i = 0; i < v.size() && i < n; ++i) out << QStringLiteral("%1 %2/s").arg(v[i].second).arg(v[i].first / seconds, 0, 'f', 1);
        return out.isEmpty() ? QStringLiteral("none") : out.join(", ");
    }
};

// CPU time (100 ns units) of one process.
quint64 cpuOf(DWORD pid) {
    HANDLE h = pid == GetCurrentProcessId() ? GetCurrentProcess() : OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return 0;
    FILETIME c, x, k, u;
    quint64 t = 0;
    if (GetProcessTimes(h, &c, &x, &k, &u))
        t = (quint64(k.dwHighDateTime) << 32 | k.dwLowDateTime) + (quint64(u.dwHighDateTime) << 32 | u.dwLowDateTime);
    if (pid != GetCurrentProcessId()) CloseHandle(h);
    return t;
}

struct CpuSnap { quint64 atlas = 0, engine = 0; qint64 at = 0; };
CpuSnap cpuNow() {
    CpuSnap s;
    s.at = QDateTime::currentMSecsSinceEpoch();
    for (unsigned long pid : Engine::instance()->processIds()) {
        const quint64 t = cpuOf(DWORD(pid));
        if (pid == GetCurrentProcessId()) s.atlas += t; else s.engine += t;
    }
    return s;
}
// Percent of one CPU core used between two snapshots.
QString cpuText(const CpuSnap& a, const CpuSnap& b) {
    const double ms = std::max<qint64>(1, b.at - a.at);
    const double atlas = (b.atlas - a.atlas) / 10000.0 / ms * 100.0;
    const double engine = (b.engine - a.engine) / 10000.0 / ms * 100.0;
    return QStringLiteral("Atlas %1%, WebView2 %2% of one core").arg(atlas, 0, 'f', 1).arg(engine, 0, 'f', 1);
}
double atlasCpu(const CpuSnap& a, const CpuSnap& b) {
    return (b.atlas - a.atlas) / 10000.0 / std::max<qint64>(1, b.at - a.at) * 100.0;
}
} // namespace

void MainWindow::smokePerf(SmokeCheck check, std::function<void()> done) {
    // 1. Startup phases, from process creation.
    {
        QStringList parts;
        qint64 prev = s_processStartMs;
        for (const auto& [name, at] : s_startupMarks) { parts << QStringLiteral("%1 +%2 ms").arg(name).arg(at - prev); prev = at; }
        check("performance: startup phases", s_processStartMs > 0 && !s_startupMarks.isEmpty(),
              QStringLiteral("from process creation: %1; total to window built %2 ms")
                  .arg(parts.join(", ")).arg(s_startupMarks.isEmpty() ? 0 : s_startupMarks.last().second - s_processStartMs));
    }
    // Every native window is one more thing Windows moves, clips and repaints on each resize; only the pages need one.
    {
        int n = 0;
        EnumChildWindows(reinterpret_cast<HWND>(winId()), [](HWND, LPARAM p) -> BOOL { ++*reinterpret_cast<int*>(p); return TRUE; },
                         reinterpret_cast<LPARAM>(&n));
        const auto kids = findChildren<QWidget*>();
        const int qtOnly = int(kids.size()), native = int(std::count_if(kids.cbegin(), kids.cend(),
                                                                       [](QWidget* c) { return c->internalWinId() != 0; }));
        check("performance: native windows", true,
              QStringLiteral("%1 child windows under the main window (%2 of %3 Qt widgets native)").arg(n).arg(native).arg(qtOnly));
    }
    auto counter = std::make_shared<WakeCounter>();
    QPointer<MainWindow> self(this);
    // 2. Idle, window active: 10 s with a page and a New Tab open, nobody touching anything.
    QTimer::singleShot(3000, this, [=] {                       // let start-up work settle first
        auto start = std::make_shared<CpuSnap>(cpuNow());
        qApp->installEventFilter(counter.get());
        QTimer::singleShot(10000, this, [=] {
            qApp->removeEventFilter(counter.get());
            const CpuSnap end = cpuNow();
            const double perSec = counter->total / 10.0;
            // The smoke run's own 10 s wait shows up as one timer: it is ours, not Atlas's.
            check("performance: idle wake-ups (window active)", perSec <= 3.0,
                  QStringLiteral("%1 timer wake-ups/s; top: %2").arg(perSec, 0, 'f', 1).arg(counter->top(6, 10.0)));
            check("performance: idle CPU (window active)", atlasCpu(*start, end) < 2.0, cpuText(*start, end));
            const auto mem = Engine::instance()->memoryBreakdown();
            QStringList kinds;
            int procs = 0;
            for (auto it = mem.kinds.cbegin(); it != mem.kinds.cend(); ++it) { kinds << QStringLiteral("%1 %2").arg(it.value()).arg(it.key()); procs += it.value(); }
            AdaptivePerformance::instance()->sampleNow();
            const auto smp = AdaptivePerformance::instance()->last();
            check("performance: background processes", procs > 0,
                  QStringLiteral("%1 WebView2 processes (%2) for %3 open tab(s), %4 awake; Atlas %5 MB, pages %6 MB, engine %7 MB")
                      .arg(procs).arg(kinds.join(", ")).arg(smp.openTabs).arg(smp.awakeTabs).arg(smp.atlasMb)
                      .arg(mem.pagesBytes / (1024 * 1024)).arg(mem.engineBytes / (1024 * 1024)));
            // 3. Minimised: Atlas should go quiet.
            counter->byClass.clear();
            counter->total = 0;
            const bool wasMax = isMaximized();
            showMinimized();
            QTimer::singleShot(1000, this, [=] {
                auto s2 = std::make_shared<CpuSnap>(cpuNow());
                qApp->installEventFilter(counter.get());
                QTimer::singleShot(8000, this, [=] {
                    qApp->removeEventFilter(counter.get());
                    const CpuSnap e2 = cpuNow();
                    check("performance: idle wake-ups (minimised)", counter->total / 8.0 <= 2.0,
                          QStringLiteral("%1 timer wake-ups/s; top: %2; %3").arg(counter->total / 8.0, 0, 'f', 1)
                              .arg(counter->top(5, 8.0)).arg(cpuText(*s2, e2)));
                    if (wasMax) showMaximized(); else showNormal();
                    activateWindow();
                    // 4. Loading: five pages at once, CPU and time until all are in.
                    auto dir = std::make_shared<QTemporaryDir>();
                    QList<QPointer<BrowserTab>> tabs;
                    for (int i = 0; i < 5; ++i) {
                        const QString path = dir->filePath(QStringLiteral("load%1.html").arg(i));
                        QFile f(path);
                        if (f.open(QIODevice::WriteOnly)) {
                            QByteArray body = "<!doctype html><title>Load " + QByteArray::number(i) + "</title><body style='font:14px Segoe UI'>";
                            for (int r = 0; r < 400; ++r) body += "<p>Paragraph " + QByteArray::number(r) + " with <b>some</b> <i>text</i> to lay out.</p>";
                            f.write(body + "</body>");
                        }
                        tabs << newTab(QUrl::fromLocalFile(path), i == 0);
                        if (tabs.last()) tabs.last()->ensureView();
                    }
                    auto s3 = std::make_shared<CpuSnap>(cpuNow());
                    auto clock = std::make_shared<QElapsedTimer>();
                    clock->start();
                    auto poll = new QTimer(this);
                    connect(poll, &QTimer::timeout, this, [=] {
                        int ready = 0;
                        for (const auto& t : tabs) if (t && t->view() && t->view()->title().startsWith("Load")) ++ready;
                        if (ready < 5 && clock->elapsed() < 30000) return;
                        poll->stop();
                        poll->deleteLater();
                        const CpuSnap e3 = cpuNow();
                        check("performance: five pages loading at once", ready == 5,
                              QStringLiteral("%1/5 loaded in %2 ms; %3").arg(ready).arg(clock->elapsed()).arg(cpuText(*s3, e3)));
                        for (const auto& t : tabs) if (t) closeTab(t);
                        QTimer::singleShot(500, this, [done, dir] { done(); });
                    });
                    poll->start(100);
                });
            });
        });
    });
}

} // namespace sb
