#include "app/Localization.h"
#include "app/Paths.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QLocale>
#include <QTranslator>

namespace sb::Localization {

static QStringList searchDirs() { return {":/i18n", Paths::dataRoot() + "/translations"}; }

QStringList availableLanguages() {
    QStringList out{"en"};
    for (const QString& dir : searchDirs()) {
        QDirIterator it(dir, {"atlas_*.qm"}, QDir::Files);
        while (it.hasNext()) {
            const QString code = QFileInfo(it.next()).completeBaseName().mid(6);
            if (!code.isEmpty() && !out.contains(code)) out << code;
        }
    }
    return out;
}

QString nativeName(const QString& code) {
    const QLocale l(code);
    QString n = l.nativeLanguageName();
    if (n.isEmpty()) n = code;
    return n.left(1).toUpper() + n.mid(1);
}

QString install(QCoreApplication* app, const QString& code) {
    QString want = code;
    if (want.isEmpty()) want = QLocale::system().uiLanguages().value(0).section('-', 0, 0).section('_', 0, 0).toLower();
    if (want.isEmpty() || want == "en") return "en";
    for (const QString& dir : searchDirs()) {
        auto* t = new QTranslator(app);
        if (t->load("atlas_" + want, dir)) {
            app->installTranslator(t);
            return want;
        }
        delete t;
    }
    return "en";
}

} // namespace sb::Localization
