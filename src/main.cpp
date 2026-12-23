#include "app/Diagnostics.h"
#include "app/Edition.h"
#include "app/Localization.h"
#include "app/Paths.h"
#include "app/UpdateManager.h"
#include "core/AdBlocker.h"
#include "core/Engine.h"
#include "features/Search.h"
#include "features/SiteStore.h"
#include "model/Workspace.h"
#include "perf/AdaptivePerformance.h"
#include "storage/Database.h"
#include "ui/AtlasLogo.h"
#include "ui/MainWindow.h"
#include "ui/redesign/SetupFlow.h"
#include "ui/Modal.h"
#include "ui/Theme.h"
#include "ui/design/SmoothSurfaces.h"
#include "InstanceLock.h"

#include <QAbstractNativeEventFilter>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QThread>
#include "perf/FrameProbe.h"
#include <QDateTime>
#include <QTimer>
#include <QIcon>
#include <QUrl>
#include <objbase.h>
#include <shobjidl.h>
#include <windows.h>

using namespace sb;

// Restart after a mode switch: the new process waits for the old one to finish writing the session first.
static void waitForParent(const QStringList& args) {
    for (const QString& a : args) {
        if (!a.startsWith("--wait-pid=")) continue;
        const DWORD pid = a.mid(11).toULong();
        if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
            WaitForSingleObject(h, 15000);
            CloseHandle(h);
        }
    }
}

// At 125 % / 150 % a page's native window can end a device pixel short of the native window around it, and Qt
// never paints a native parent under a native child: that seam showed black. Qt's own child windows answer
// Windows' erase with the theme surface instead (Qt paints over it everywhere else; WebView2's windows don't pass
// through here).
class SeamFiller : public QAbstractNativeEventFilter {
public:
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override {
        if (type != "windows_generic_MSG") return false;
        const MSG* msg = static_cast<const MSG*>(message);
        if (msg->message != WM_ERASEBKGND || !(GetWindowLongPtrW(msg->hwnd, GWL_STYLE) & WS_CHILD)) return false;
        const QColor c = sb::Theme::instance()->surface();
        RECT rc;
        GetClientRect(msg->hwnd, &rc);
        HBRUSH b = CreateSolidBrush(RGB(c.red(), c.green(), c.blue()));
        FillRect(reinterpret_cast<HDC>(msg->wParam), &rc, b);
        DeleteObject(b);
        *result = 1;
        return true;
    }
};

// QApplication that can time every event it delivers, only while a FrameProbe is recording (smoke run, or
// Ctrl+K > Record Performance). Otherwise notify() is the plain Qt path plus one pointer check.
class AtlasApplication : public QApplication {
public:
    using QApplication::QApplication;
    bool notify(QObject* o, QEvent* e) override {
        // Only the UI thread is timed: notify() also runs on worker threads, and the probe's tables are not shared.
        if (!sb::FrameProbe::s_active || QThread::currentThread() != thread()) return QApplication::notify(o, e);
        // Read now: the handler may delete the receiver, and a posted event is freed once delivered.
        const char* cls = o ? o->metaObject()->className() : nullptr;
        const QString name = o ? o->objectName() : QString();
        const int type = e ? int(e->type()) : 0;
        sb::FrameProbe::eventBegin();
        const bool r = QApplication::notify(o, e);
        sb::FrameProbe::eventEnd(cls, name, type);
        return r;
    }
};

int main(int argc, char* argv[]) {
    // Start-up is measured from the moment Windows created the process (DLL loading included), not from main().
    qint64 processStart = QDateTime::currentMSecsSinceEpoch();
    {
        FILETIME created{}, exited{}, kernel{}, user{};
        if (GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) {
            const quint64 t = (quint64(created.dwHighDateTime) << 32) | created.dwLowDateTime;     // 100 ns since 1601
            processStart = qint64(t / 10000ULL) - 11644473600000LL;
        }
    }
    // WebView2 requires a single-threaded apartment on the UI thread.
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    // Own taskbar identity, so Atlas Redesign isn't grouped with (or pinned as) the classic Atlas.
    SetCurrentProcessExplicitAppUserModelID(L"Atlas.Redesign");

    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    AtlasApplication app(argc, argv);
    QApplication::setApplicationName("Atlas");               // shared data folder name (%LOCALAPPDATA%\Atlas)
    QApplication::setApplicationDisplayName("Atlas");
    QApplication::setWindowIcon(AtlasLogo::appIcon());
    QApplication::setOrganizationName("Atlas");
    QApplication::setApplicationVersion(SB_VERSION);
    QApplication::setQuitOnLastWindowClosed(false);

    const QStringList flags = app.arguments().mid(1);
    QString smokeReport, smokeEdition;
    int smokeHold = 0;
    for (const QString& a : flags) {
        if (a.startsWith("--data-dir=")) Paths::setDataRootOverride(a.mid(11));     // tests / portable use
        if (a.startsWith("--smoke-test=")) smokeReport = a.mid(13);
        if (a.startsWith("--smoke-edition=")) smokeEdition = a.mid(16);
        if (a.startsWith("--smoke-shots=")) MainWindow::s_smokeShotsDir = a.mid(14);
        if (a.startsWith("--smoke-hold=")) smokeHold = a.mid(13).toInt();
        if (a.startsWith("--smoke-label=")) MainWindow::s_smokeLabel = a.mid(14);
    }
    MainWindow::s_processStartMs = processStart;
    waitForParent(flags);
    Diagnostics::installCrashHandler(SB_VERSION, UpdateManager::buildCommit());

    // Coming from SearchBrowser: carry %LOCALAPPDATA%\SearchBrowser over to %LOCALAPPDATA%\Atlas before anything opens it.
    const bool migrated = Engine::migrateLegacyData();

    // Shared data: the classic Atlas.exe and this build must never run at the same time.
    static atlas::InstanceLock dataLock;
    const auto lock = dataLock.acquire(Paths::dataRoot(), atlas::InstanceLock::Build::Redesign, true);
    if (lock != atlas::InstanceLock::Result::Acquired) {
        if (!smokeReport.isEmpty()) return 3;                          // smoke test: "refused" is the expected outcome
        if (lock == atlas::InstanceLock::Result::Error) {
            CustomModalDialog::info(nullptr, "Atlas", QObject::tr("Atlas couldn't lock its data folder:\n%1").arg(dataLock.errorString()));
            return 1;
        }
        const QString what = lock == atlas::InstanceLock::Result::LegacyRunning
            ? QObject::tr("An older Atlas window is open.") : QObject::tr("Atlas is open.");
        if (CustomModalDialog::question(nullptr, QObject::tr("Close Atlas first"),
                what + QObject::tr(" Atlas and Atlas Redesign share your bookmarks, history, Spaces and sign-ins, so only one can "
                                   "run at a time. Close it, then open Atlas Redesign again."),
                QObject::tr("Show Atlas")))
            atlas::InstanceLock::activateOtherBuild(atlas::InstanceLock::Build::Classic);
        return 0;
    }

    MainWindow::s_startupMarks << qMakePair(QStringLiteral("lock acquired"), QDateTime::currentMSecsSinceEpoch());
    QString error;
    if (!Engine::instance()->initialize(&error)) {
        CustomModalDialog::info(nullptr, "Atlas", error);
        return 1;
    }
    MainWindow::s_startupMarks << qMakePair(QStringLiteral("engine ready"), QDateTime::currentMSecsSinceEpoch());
    if (!Database::open(&error)) {
        CustomModalDialog::info(nullptr, "Atlas", QObject::tr("Can't open the browser database:\n%1").arg(error));
        return 1;
    }
    // A staged update (downloaded after its deadline) installs now, before any window opens, then reopens Atlas.
    if (smokeReport.isEmpty() && UpdateManager::applyStagedUpdate()) return 0;

    Localization::install(&app, Database::setting("ui.language").toString());
    if (migrated) Database::setSetting("hasCompletedOnboarding", false);   // existing users see the new tour once
    EditionManager::instance()->load();                                     // applies a pending mode switch
    if (!smokeEdition.isEmpty()) EditionManager::instance()->forceForSession(EditionPolicy::fromId(smokeEdition));
    Diagnostics::setContext("edition", EditionPolicy::id(EditionManager::instance()->edition()));
    {
        QString args = Database::setting("engine.args").toString();
        // CI smoke test: its media pages start playing without a click (a person starts them on real sites).
        if (!smokeReport.isEmpty()) args += " --autoplay-policy=no-user-gesture-required";
        Engine::instance()->setExtraBrowserArgs(args.trimmed());
    }
    MainWindow::s_startupMarks << qMakePair(QStringLiteral("database open"), QDateTime::currentMSecsSinceEpoch());
    // Interface font shipped beside the exe (MiSans, fetched from Xiaomi at build time); Windows' own font otherwise.
    for (const QFileInfo& fi : QDir(QCoreApplication::applicationDirPath() + "/fonts").entryInfoList({"*.ttf", "*.otf"}, QDir::Files))
        QFontDatabase::addApplicationFont(fi.absoluteFilePath());
    static SeamFiller seams;
    qApp->installNativeEventFilter(&seams);
    sb::SmoothSurfaces::install();          // antialiased rounded backgrounds for themed widgets (see the header)
    Theme::instance()->init();
    Workspace::instance()->load();
    Workspace::instance()->ensureDefaultWorkspaces();
    SiteStore::instance()->load();
    Search::instance()->load();
    AdBlocker::instance()->start();
    AdaptivePerformance::instance()->start();

    // First run of the redesign (new users, and existing Atlas users the first time they open it): welcome, tour,
    // mode and appearance, before the browser window exists so the chosen mode needs no restart.
    QList<OnboardingDialog::ImportChoice> setupImports;
    const bool unattended = !smokeReport.isEmpty() || smokeHold > 0 || flags.contains("--private") || flags.contains("--window");
    if (!unattended && !EditionManager::instance()->chosen()) setupImports = SetupFlow::runFirstRun();

    // --private: Guest / InPrivate window (in-memory, nothing saved).  --window: an extra window (torn-off tab).
    MainWindow::s_privateWindow = flags.contains("--private");
    MainWindow::s_ephemeral = MainWindow::s_privateWindow || flags.contains("--window") || !smokeReport.isEmpty() || smokeHold > 0;
    if (!smokeReport.isEmpty() || smokeHold > 0) Database::setSetting("hasCompletedOnboarding", true);   // no tour in CI runs

    MainWindow::s_startupMarks << qMakePair(QStringLiteral("data loaded"), QDateTime::currentMSecsSinceEpoch());
    MainWindow w;
    MainWindow::s_startupMarks << qMakePair(QStringLiteral("window built"), QDateTime::currentMSecsSinceEpoch());
    w.show();
    if (!setupImports.isEmpty()) QTimer::singleShot(600, &w, [&w, setupImports] { w.importFromSetup(setupImports); });
    if (!smokeReport.isEmpty()) w.runSmokeTest(smokeReport);
    if (smokeHold > 0) QTimer::singleShot(smokeHold * 1000, &app, [] { QApplication::exit(0); });

    // Opened as the default browser / with a URL argument
    for (const QString& a : flags) {
        if (a.startsWith('-')) continue;
        const QUrl u = QUrl::fromUserInput(a);
        if (u.isValid()) w.openUrl(u, true);
    }

    const int rc = app.exec();
    CoUninitialize();
    return rc;
}
