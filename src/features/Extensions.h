#pragma once
#include <QHash>
#include <QIcon>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QJsonObject>
#include <QList>
#include <QPair>
#include <functional>

namespace sb {

class WebView;

// Per-profile Chrome extension bookkeeping on top of ICoreWebView2Profile7.
//
// WebView2 keeps extensions it has loaded in the profile, but Atlas also keeps its own small registry next to the
// profile's user-data folder (<profile>/atlas_extensions.json: id -> folder, enabled) so that:
//   * on launch (and the first time a profile is used) every enabled unpacked extension found in
//     %LOCALAPPDATA%/Atlas/Extensions/ or <profile>/Extensions/ that the profile doesn't have yet is loaded again
//     with AddBrowserExtension (e.g. after the runtime's own state was cleared);
//   * the toolbar can show each extension's icon and open its action popup (manifest.json: name, icons,
//     action.default_popup / browser_action.default_popup, options_page / options_ui.page).
// Calls need a live ICoreWebView2 of the profile: an open tab's view when one exists (viewProvider), otherwise a
// hidden "service" view that is created on demand and released a minute after the last use.
class Extensions : public QObject {
    Q_OBJECT
public:
    struct Info {
        QString id, name, folder, popup, options;
        QString sidePanel;          // side_panel.default_path (opened by Atlas in a peek window)
        QString actionShortcut;     // commands._execute_action suggested key, Chrome syntax
        QList<QPair<QString, QString>> commands;   // other commands: name, suggested key (Chrome syntax)
        bool hasAction = false;     // manifest has action / browser_action (a toolbar button in Chrome)
        bool compat = false;        // the quiet compatibility shim is in place (clicks and commands reach it)
        QIcon icon;
        bool enabled = true;
    };
    static Extensions* instance();

    // MainWindow: returns a ready view of that profile, or nullptr (then a hidden service view is used).
    std::function<WebView*(const QString& profileId)> viewProvider;

    void withProfileView(const QString& profileId, std::function<void(WebView*)> fn);
    void list(const QString& profileId, std::function<void(bool ok, const QList<Info>& list)> done);
    // Cached result of the last list() for the toolbar (empty until the first one finishes).
    QList<Info> cached(const QString& profileId) const { return m_cache.value(profileId); }
    void install(const QString& profileId, const QString& folder, std::function<void(bool ok, const QString& nameOrError)> done);
    void setEnabled(const QString& profileId, const QString& id, bool on, std::function<void(bool)> done = {});
    void remove(const QString& profileId, const QString& id, std::function<void(bool)> done = {});
    void syncOnLaunch(const QString& profileId);   // once per profile per run
    void refresh(const QString& profileId);       // re-list and emit changed()

    static QString manifestOptions(const QString& folder);

    // Asks an extension's worker through the compatibility layer (see ExtensionCompat): op "click" runs its
    // action.onClicked listeners for `page`, "command" runs commands.onCommand with `command`, "badge" reads the
    // badge text and colour. `done` gets the bridge page's answer ({ok, listeners} / {ok, text, color} / {ok:false, error}).
    void bridge(const QString& profileId, const QString& id, const QString& op, const QUrl& page,
                const QString& command, std::function<void(const QJsonObject&)> done);

signals:
    void changed(const QString& profileId);

private:
    Extensions() = default;
    QString folderFor(const QString& profileId, const QString& id) const;
    void remember(const QString& profileId, const QString& id, const QString& folder, bool enabled);
    void forget(const QString& profileId, const QString& id);
    QHash<QString, QPair<QString, bool>> registry(const QString& profileId) const;   // id -> (folder, enabled)
    void touchService(const QString& profileId);
    void runBridge();
    struct BridgeReq { QString profileId, id, op; QUrl page; QString command; std::function<void(const QJsonObject&)> done; };
    QList<BridgeReq> m_bridgeQueue;
    QHash<QString, QPointer<WebView>> m_bridgeView;

    QHash<QString, QList<Info>> m_cache;
    QHash<QString, QPointer<WebView>> m_service;
    QSet<QString> m_synced;
};

} // namespace sb
