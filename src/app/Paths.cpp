#include "app/Paths.h"
#include <QDir>
#include <QStandardPaths>

namespace sb::Paths {

static QString& overrideDir() { static QString s; return s; }

void setDataRootOverride(const QString& dir) { overrideDir() = dir; }

QString dataRoot() {
    QString base = overrideDir();
    if (base.isEmpty()) base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/Atlas";
    QDir d(base);
    d.mkpath(".");
    return QDir::toNativeSeparators(d.absolutePath());
}

static QString sub(const char* name) {
    QDir d(dataRoot() + "/" + QLatin1String(name));
    d.mkpath(".");
    return QDir::toNativeSeparators(d.absolutePath());
}

QString backupsDir() { return sub("backups"); }
QString crashDir() { return sub("crashes"); }
QString stagingDir() { return sub("updates"); }

} // namespace sb::Paths
