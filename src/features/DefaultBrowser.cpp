#include "features/DefaultBrowser.h"
#include <QCoreApplication>
#include <QDir>
#include <QObject>
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

namespace sb::DefaultBrowser {

static const wchar_t* kProgId = L"SearchBrowserHTML";
static const wchar_t* kClient = L"Software\\Clients\\StartMenuInternet\\SearchBrowser";

// Writes a REG_SZ value (name == nullptr: the key's default value) under HKCU, creating the key.
static bool setString(const std::wstring& key, const wchar_t* name, const std::wstring& value) {
    HKEY h = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &h, nullptr) != ERROR_SUCCESS)
        return false;
    const LONG rc = RegSetValueExW(h, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                                   DWORD((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(h);
    return rc == ERROR_SUCCESS;
}

bool registerForCurrentUser(QString* error) {
    const std::wstring exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath()).toStdWString();
    const std::wstring open = L"\"" + exe + L"\" \"%1\"";
    const std::wstring icon = exe + L",0";
    const std::wstring progKey = std::wstring(L"Software\\Classes\\") + kProgId;
    const std::wstring client = kClient;
    bool ok = true;

    // ProgID that opens links and .html files with us
    ok &= setString(progKey, nullptr, L"Search Browser HTML Document");
    ok &= setString(progKey, L"URL Protocol", L"");
    ok &= setString(progKey + L"\\DefaultIcon", nullptr, icon);
    ok &= setString(progKey + L"\\shell\\open\\command", nullptr, open);
    ok &= setString(progKey + L"\\Application", L"ApplicationName", L"Search");
    ok &= setString(progKey + L"\\Application", L"ApplicationIcon", icon);

    // StartMenuInternet client + capabilities
    ok &= setString(client, nullptr, L"Search");
    ok &= setString(client + L"\\DefaultIcon", nullptr, icon);
    ok &= setString(client + L"\\shell\\open\\command", nullptr, L"\"" + exe + L"\"");
    const std::wstring caps = client + L"\\Capabilities";
    ok &= setString(caps, L"ApplicationName", L"Search");
    ok &= setString(caps, L"ApplicationDescription", L"A calm, minimal web browser.");
    ok &= setString(caps, L"ApplicationIcon", icon);
    for (const wchar_t* scheme : {L"http", L"https", L"ftp"})
        ok &= setString(caps + L"\\URLAssociations", scheme, kProgId);
    for (const wchar_t* ext : {L".htm", L".html", L".shtml", L".xht", L".xhtml", L".svg", L".webp", L".pdf"}) {
        ok &= setString(caps + L"\\FileAssociations", ext, kProgId);
        ok &= setString(std::wstring(L"Software\\Classes\\") + ext + L"\\OpenWithProgids", kProgId, L"");
    }
    ok &= setString(caps + L"\\StartMenu", L"StartMenuInternet", L"SearchBrowser");
    ok &= setString(L"Software\\RegisteredApplications", L"SearchBrowser", caps);

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    if (!ok && error) *error = QObject::tr("Some registry entries couldn't be written.");
    return ok;
}

bool isRegistered() {
    HKEY h = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0, KEY_QUERY_VALUE, &h) != ERROR_SUCCESS) return false;
    const bool ok = RegQueryValueExW(h, L"SearchBrowser", nullptr, nullptr, nullptr, nullptr) == ERROR_SUCCESS;
    RegCloseKey(h);
    return ok;
}

void openDefaultAppsSettings() {
    // Jumps straight to our app's page on Windows 11; Windows 10 opens the Default apps list.
    ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps?registeredAppUser=SearchBrowser", nullptr, nullptr, SW_SHOWNORMAL);
}

} // namespace sb::DefaultBrowser
