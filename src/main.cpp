#include "core/AdBlocker.h"
#include "core/Engine.h"
#include "features/Search.h"
#include "features/SiteStore.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"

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
    QApplication::setApplicationName("SearchBrowser");
    QApplication::setWindowIcon(QIcon(":/icons/app.png"));
    QApplication::setOrganizationName("SearchBrowser");
    QApplication::setApplicationVersion(SB_VERSION);
    QApplication::setQuitOnLastWindowClosed(false);

    QString error;
    if (!Engine::instance()->initialize(&error)) {
        sb::CustomModalDialog::info(nullptr, "Search", error);
        return 1;
    }
    if (!Database::open(&error)) {
        sb::CustomModalDialog::info(nullptr, "Search", QObject::tr("Can't open the browser database:\n%1").arg(error));
        return 1;
    }

    Engine::instance()->setExtraBrowserArgs(Database::setting("engine.args").toString());
    Theme::instance()->init();
    Workspace::instance()->load();
    SiteStore::instance()->load();
    Search::instance()->load();
    AdBlocker::instance()->start();

    MainWindow w;
    w.show();

    // Opened as the default browser / with a URL argument
    const QStringList args = app.arguments().mid(1);
    for (const QString& a : args) {
        if (a.startsWith('-')) continue;
        const QUrl u = QUrl::fromUserInput(a);
        if (u.isValid()) w.openUrl(u, true);
    }

    const int rc = app.exec();
    CoUninitialize();
    return rc;
}
