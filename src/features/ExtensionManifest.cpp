#include "features/ExtensionManifest.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <map>

namespace sb {

static QStringList strings(const QJsonValue& v) {
    QStringList out;
    if (v.isString()) out << v.toString();
    for (const auto& x : v.toArray()) if (x.isString()) out << x.toString();
    return out;
}

static QString bestIcon(const QJsonValue& v) {
    if (v.isString()) return v.toString();
    const QJsonObject o = v.toObject();
    std::map<int, QString> bySize;
    for (auto it = o.begin(); it != o.end(); ++it) bySize[it.key().toInt()] = it.value().toString();
    for (const auto& [size, path] : bySize) if (size >= 32) return path;
    return bySize.empty() ? QString() : bySize.rbegin()->second;
}

static QString resolveMessage(const QString& raw, const QString& folder, const QString& defaultLocale) {
    if (!raw.startsWith("__MSG_") || !raw.endsWith("__") || folder.isEmpty()) return raw;
    const QString key = raw.mid(6, raw.size() - 8);
    QStringList locales;
    if (!defaultLocale.isEmpty()) locales << defaultLocale;
    locales << "en" << "en_US";
    for (const QString& loc : locales) {
        QFile f(QDir(folder).filePath("_locales/" + loc + "/messages.json"));
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonObject msgs = QJsonDocument::fromJson(f.readAll()).object();
        for (auto it = msgs.begin(); it != msgs.end(); ++it)   // keys are case-insensitive
            if (it.key().compare(key, Qt::CaseInsensitive) == 0) return it.value().toObject().value("message").toString();
    }
    return raw;
}

ExtensionManifest ExtensionManifest::parse(const QByteArray& json, const QString& folder) {
    ExtensionManifest m;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        m.error = err.error != QJsonParseError::NoError ? err.errorString() : QStringLiteral("manifest is not an object");
        return m;
    }
    const QJsonObject o = doc.object();
    m.manifestVersion = o.value("manifest_version").toInt();
    const QString locale = o.value("default_locale").toString();
    m.name = resolveMessage(o.value("name").toString(), folder, locale);
    m.description = resolveMessage(o.value("description").toString(), folder, locale);
    m.version = o.value("version").toString();
    for (const char* key : {"action", "browser_action", "page_action"}) {
        const QJsonObject a = o.value(QLatin1String(key)).toObject();
        if (m.popup.isEmpty()) m.popup = a.value("default_popup").toString();
        if (m.iconPath.isEmpty()) m.iconPath = bestIcon(a.value("default_icon"));
    }
    if (m.iconPath.isEmpty()) m.iconPath = bestIcon(o.value("icons"));
    m.options = o.value("options_ui").toObject().value("page").toString();
    if (m.options.isEmpty()) m.options = o.value("options_page").toString();
    const QJsonObject bg = o.value("background").toObject();
    m.serviceWorker = bg.value("service_worker").toString();
    m.backgroundScripts = strings(bg.value("scripts"));
    if (bg.contains("page")) m.backgroundScripts << bg.value("page").toString();
    for (const QString& p : strings(o.value("permissions"))) {
        if (p.contains("://") || p == "<all_urls>") m.hostPermissions << p; else m.permissions << p;
    }
    m.hostPermissions += strings(o.value("host_permissions"));
    for (const auto& cs : o.value("content_scripts").toArray()) {
        m.hasContentScripts = true;
        m.contentScriptMatches += strings(cs.toObject().value("matches"));
    }
    m.contentScriptMatches.removeDuplicates();
    if (m.manifestVersion != 2 && m.manifestVersion != 3) {
        m.error = QStringLiteral("unsupported manifest_version %1").arg(m.manifestVersion);
        return m;
    }
    if (m.name.isEmpty()) { m.error = QStringLiteral("manifest has no name"); return m; }
    m.valid = true;
    return m;
}

ExtensionManifest ExtensionManifest::read(const QString& folder) {
    QFile f(QDir(folder).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) {
        ExtensionManifest m;
        m.error = QStringLiteral("no manifest.json in %1").arg(folder);
        return m;
    }
    QByteArray bytes = f.readAll();
    if (bytes.startsWith("\xEF\xBB\xBF")) bytes.remove(0, 3);   // some stores ship a UTF-8 BOM
    return parse(bytes, folder);
}

QStringList ExtensionManifest::unsupportedApis() const {
    // Browser-UI surfaces an embedded WebView2 has no window chrome for (side panel, screen/tab capture pickers).
    static const QStringList none{"sidePanel", "tabCapture", "desktopCapture"};
    QStringList out;
    for (const QString& p : permissions) if (none.contains(p)) out << p;
    return out;
}

} // namespace sb
