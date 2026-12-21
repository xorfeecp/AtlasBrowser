#include "core/AdBlocker.h"
#include "core/Engine.h"
#include "features/Search.h"
#include "features/SiteStore.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/AtlasLogo.h"
#include "InstanceLock.h"

#include <QApplication>
#include <QIcon>
#include "ui/Modal.h"
#include <QUrl>
#include <objbase.h>

using namespace sb;

int main(int argc, char* argv[]) {
    // WebView2 requires a single-threaded apartment on the UI thread.
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    QApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QApplication app(argc, argv);
    QApplication::setApplicationName("Atlas");
    QApplication::setWindowIcon(AtlasLogo::appIcon());
    QApplication::setOrganizationName("Atlas");
    QApplication::setApplicationVersion(SB_VERSION);
    QApplication::setQuitOnLastWindowClosed(false);

    // Coming from SearchBrowser: carry %LOCALAPPDATA%\SearchBrowser over to %LOCALAPPDATA%\Atlas before anything opens it.
    const bool migrated = Engine::migrateLegacyData();

    // Atlas and Atlas Redesign share this data folder: only one of the two builds may run at a time.
    // (Extra windows of Atlas itself are separate processes of the same build and share the lock.)
    static atlas::InstanceLock dataLock;
    const auto lockResult = dataLock.acquire(Engine::dataRoot(), atlas::InstanceLock::Build::Classic, false);
    if (lockResult == atlas::InstanceLock::Result::OtherBuildRunning) {
        if (!atlas::InstanceLock::activateOtherBuild(atlas::InstanceLock::Build::Redesign))
            sb::CustomModalDialog::info(nullptr, "Atlas",
                QObject::tr("Atlas Redesign is open. Both use the same bookmarks, history and sign-ins, so only one can run "
                            "at a time.\n\nClose Atlas Redesign, then open Atlas again."));
        return 0;
    }
    if (lockResult == atlas::InstanceLock::Result::Error) {
        sb::CustomModalDialog::info(nullptr, "Atlas", QObject::tr("Atlas couldn't lock its data folder:\n%1").arg(dataLock.errorString()));
        return 1;
    }

    QString error;
    if (!Engine::instance()->initialize(&error)) {
        sb::CustomModalDialog::info(nullptr, "Atlas", error);
        return 1;
    }
    if (!Database::open(&error)) {
        sb::CustomModalDialog::info(nullptr, "Atlas", QObject::tr("Can't open the browser database:\n%1").arg(error));
        return 1;
    }

    if (migrated) Database::setSetting("hasCompletedOnboarding", false);   // existing users see the new tour once
    Engine::instance()->setExtraBrowserArgs(Database::setting("engine.args").toString());
    Theme::instance()->init();
    Workspace::instance()->load();
    Workspace::instance()->ensureDefaultWorkspaces();
    SiteStore::instance()->load();
    Search::instance()->load();
    AdBlocker::instance()->start();

    // --private: Guest / InPrivate window (in-memory, nothing saved).  --window: an extra window (torn-off tab).
    const QStringList flags = app.arguments().mid(1);
    MainWindow::s_privateWindow = flags.contains("--private");
    MainWindow::s_ephemeral = MainWindow::s_privateWindow || flags.contains("--window");

    MainWindow w;
    w.show();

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
