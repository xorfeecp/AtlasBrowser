#pragma once
#include "core/ComUtil.h"
#include <QObject>
#include <QMap>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QList>
#include <vector>

namespace sb {

// Loads WebView2Loader, and owns one ICoreWebView2Environment per Profile.
// Each profile gets its own user-data folder:
//   %LOCALAPPDATA%\Atlas\Profiles\<id>
// so cookies, sign-ins, extensions and history are completely separate.
// Private tabs use the same environment with an InPrivate controller, which
// keeps everything in memory and is wiped when the last private view closes.
class Engine : public QObject {
    Q_OBJECT
public:
    using EnvCallback = std::function<void(ICoreWebView2Environment*)>;

    static Engine* instance();
    bool initialize(QString* error);
    QString runtimeVersion() const { return m_runtimeVersion; }

    static QString dataRoot();                       // %LOCALAPPDATA%\Atlas
    // First Atlas launch: moves %LOCALAPPDATA%\SearchBrowser to %LOCALAPPDATA%\Atlas when Atlas has no data yet,
    // so bookmarks, settings, sign-ins and passwords carry over. Returns true when something was migrated.
    static bool migrateLegacyData();
    static QString profileDir(const QString& profileId);

    void withEnvironment(const QString& profileId, EnvCallback cb);
    ICoreWebView2Environment* environmentIfReady(const QString& profileId) const;

    // Private bytes of this process plus every WebView2 process of every profile (browser, renderers, GPU, utility),
    // via ICoreWebView2Environment8::GetProcessInfos + GetProcessMemoryInfo. Used by the Zen RAM badge.
    quint64 memoryUsageBytes() const;
    // WebView2 memory by process kind: renderers (web pages, extension workers, frames) vs the rest of the engine
    // (browser process, GPU, network and other utilities). Private bytes; Atlas's own process is not included.
    struct MemoryBreakdown { quint64 pagesBytes = 0, engineBytes = 0; int pageProcesses = 0; QMap<QString, int> kinds; };   // kinds: process kind -> count
    MemoryBreakdown memoryBreakdown() const;
    // This process plus every WebView2 process of every live profile (for CPU sampling).
    QList<unsigned long> processIds() const;

    void setExtraBrowserArgs(const QString& args) { m_extraArgs = args; }
    void setExtensionsEnabled(bool on) { m_extensions = on; }

private:
    Engine() = default;
    struct EnvState {
        com::ComPtr<ICoreWebView2Environment> env;
        bool creating = false;
        std::vector<EnvCallback> waiting;
    };
    QHash<QString, EnvState> m_envs;
    QString m_runtimeVersion;
    QString m_extraArgs;
    bool m_extensions = true;
};

} // namespace sb
