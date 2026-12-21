#pragma once
#include <QString>

namespace sb {

// Per-user (no admin rights) registration as a web browser under HKCU\Software\Classes, StartMenuInternet and
// RegisteredApplications, so Windows lists "Search" in Settings › Apps › Default apps. Windows 10/11 don't let apps
// set themselves as the default silently, so this then opens that Settings page on our entry.
namespace DefaultBrowser {
bool registerForCurrentUser(QString* error = nullptr);
void openDefaultAppsSettings();
bool isRegistered();
}

} // namespace sb
