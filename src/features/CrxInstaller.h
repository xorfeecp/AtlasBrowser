#pragma once
#include <QObject>
#include <QString>
#include <QPair>
#include <QList>
#include <QUrl>
#include <QIcon>
#include <functional>

class QNetworkAccessManager;

namespace sb {

// Turns Chrome extensions (.crx files or Chrome Web Store listings) into unpacked folders that WebView2 can load
// with ICoreWebView2Profile7::AddBrowserExtension:
//   %LOCALAPPDATA%\Atlas\Extensions\<id>\manifest.json
// A CRX3 file is "Cr24" + version (3) + header size + a protobuf header, followed by a plain ZIP archive. The header is
// stripped and the ZIP is extracted with the tar.exe that ships with Windows 10/11 (PowerShell Expand-Archive as a
// fallback). Chrome's "_metadata" folder is removed because WebView2 refuses names that start with '_'.
class CrxInstaller : public QObject {
    Q_OBJECT
public:
    static CrxInstaller* instance();

    static QString extensionsRoot();
    // 32-letter (a-p) extension id from a Web Store URL, or the id itself; empty when there is none.
    static QString idFromStoreText(const QString& text);
    static bool isStoreDetailUrl(const QUrl& url);
    // CRX2/CRX3 signing key (the one matching the header's crx_id) and the extension id it yields.
    static QByteArray publicKey(const QByteArray& crx, QString* id = nullptr);
    // manifest.json helpers for an unpacked folder.
    static QString manifestName(const QString& dir);     // resolves __MSG_*__ from _locales
    static QString manifestPopup(const QString& dir);
    static QString manifestSidePanel(const QString& dir);         // side_panel.default_path
    static QString manifestActionShortcut(const QString& dir);    // commands._execute_action key ("Alt+Shift+Y")
    static QList<QPair<QString, QString>> manifestCommands(const QString& dir);   // other commands: name, key
    static bool manifestHasAction(const QString& dir);    // action / browser_action default_popup
    static QIcon manifestIcon(const QString& dir);
    static QString folderForId(const QString& id);       // Extensions/<id>[/<sub>] holding manifest.json

    using Done = std::function<void(bool ok, const QString& folderOrError)>;
    // Unpack a local .crx / .zip. idHint names the target folder (derived from the file when empty).
    void unpackFile(const QString& crxPath, const QString& idHint, Done done);
    // Download the extension from the Chrome Web Store update service and unpack it.
    void installFromStore(const QString& idOrUrl, const QString& browserVersion, Done done);

private:
    CrxInstaller() = default;
    static bool stripHeader(const QByteArray& crx, QByteArray* zip, QString* error);
    static bool extractZip(const QString& zipPath, const QString& dir, QString* error);
    QNetworkAccessManager* m_net = nullptr;
};

} // namespace sb
