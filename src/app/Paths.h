#pragma once
#include <QString>

namespace sb {

// Where Atlas keeps its data. Both executables (Atlas.exe and AtlasBrowser-Redesign.exe) use the same folder:
//   %LOCALAPPDATA%\Atlas   (browser.db, WebView2 profile folders, extension registries, backups)
// Tests (and --data-dir=<path>) can point it somewhere else before anything opens it.
namespace Paths {
QString dataRoot();
void setDataRootOverride(const QString& dir);
QString backupsDir();          // <data>\backups
QString crashDir();            // <data>\crashes
QString stagingDir();          // <data>\updates (staged installers)
}

} // namespace sb
