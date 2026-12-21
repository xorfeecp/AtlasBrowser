#pragma once
#include <QString>
#include <QStringList>

namespace sb {

// What Atlas needs to know about an unpacked extension, read from its manifest.json (pure, unit tested).
struct ExtensionManifest {
    bool valid = false;
    QString error;
    int manifestVersion = 0;
    QString name;                 // __MSG_x__ resolved from _locales/<default_locale>/messages.json
    QString version;
    QString description;
    QString popup;                // action / browser_action / page_action default_popup (relative path)
    QString options;              // options_ui.page or options_page
    QString iconPath;             // best icon >= 32px (relative path), from action icons or top-level icons
    QString serviceWorker;        // MV3 background.service_worker
    QStringList backgroundScripts;// MV2 background.scripts / page
    QStringList permissions;
    QStringList hostPermissions;  // MV3 host_permissions or MV2 URL patterns in permissions
    QStringList contentScriptMatches;
    bool hasContentScripts = false;

    // Permissions for browser-UI surfaces that may not be available inside Atlas (a hint in the extension manager).
    QStringList unsupportedApis() const;

    static ExtensionManifest read(const QString& folder);
    static ExtensionManifest parse(const QByteArray& json, const QString& folderForLocales = {});
};

} // namespace sb
