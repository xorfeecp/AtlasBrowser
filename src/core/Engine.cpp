#include "core/Engine.h"
#include <QDir>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QDebug>

namespace sb {

using namespace com;

namespace {

using CreateEnvFn = HRESULT(STDAPICALLTYPE*)(PCWSTR, PCWSTR, ICoreWebView2EnvironmentOptions*,
                                             ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler*);
using GetVersionFn = HRESULT(STDAPICALLTYPE*)(PCWSTR, LPWSTR*);

CreateEnvFn g_createEnv = nullptr;
GetVersionFn g_getVersion = nullptr;

// Our own ICoreWebView2EnvironmentOptions implementation (no WRL needed).
class EnvOptions final : public ICoreWebView2EnvironmentOptions,
                         public ICoreWebView2EnvironmentOptions6 {
public:
    EnvOptions(std::wstring args, bool extensions) : args_(std::move(args)), ext_(extensions) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --ref_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, __uuidof(ICoreWebView2EnvironmentOptions)))
            *ppv = static_cast<ICoreWebView2EnvironmentOptions*>(this);
        else if (IsEqualIID(riid, __uuidof(ICoreWebView2EnvironmentOptions6)))
            *ppv = static_cast<ICoreWebView2EnvironmentOptions6*>(this);
        else { *ppv = nullptr; return E_NOINTERFACE; }
        AddRef();
        return S_OK;
    }

    // ICoreWebView2EnvironmentOptions
    HRESULT STDMETHODCALLTYPE get_AdditionalBrowserArguments(LPWSTR* v) override { *v = dup(args_); return S_OK; }
    HRESULT STDMETHODCALLTYPE put_AdditionalBrowserArguments(LPCWSTR v) override { args_ = v ? v : L""; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_Language(LPWSTR* v) override { *v = dup(lang_); return S_OK; }
    HRESULT STDMETHODCALLTYPE put_Language(LPCWSTR v) override { lang_ = v ? v : L""; return S_OK; }
    HRESULT STDMETHODCALLTYPE get_TargetCompatibleBrowserVersion(LPWSTR* v) override { *v = dup(L"120.0.2210.55"); return S_OK; }
    HRESULT STDMETHODCALLTYPE put_TargetCompatibleBrowserVersion(LPCWSTR) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE get_AllowSingleSignOnUsingOSPrimaryAccount(BOOL* v) override { *v = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_AllowSingleSignOnUsingOSPrimaryAccount(BOOL) override { return S_OK; }

    // ICoreWebView2EnvironmentOptions6
    HRESULT STDMETHODCALLTYPE get_AreBrowserExtensionsEnabled(BOOL* v) override { *v = ext_ ? TRUE : FALSE; return S_OK; }
    HRESULT STDMETHODCALLTYPE put_AreBrowserExtensionsEnabled(BOOL v) override { ext_ = v; return S_OK; }

private:
    std::atomic<ULONG> ref_{1};
    std::wstring args_, lang_;
    bool ext_;
};

} // namespace

Engine* Engine::instance() {
    static Engine* e = new Engine;
    return e;
}

QString Engine::dataRoot() {
    // %LOCALAPPDATA%\SearchBrowser  (GenericDataLocation == %LOCALAPPDATA% on Windows)
    const QString base = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    QDir d(base + "/SearchBrowser");
    d.mkpath(".");
    return QDir::toNativeSeparators(d.absolutePath());
}

QString Engine::profileDir(const QString& profileId) {
    QDir d(dataRoot() + "/Profiles/" + profileId);
    d.mkpath(".");
    return QDir::toNativeSeparators(d.absolutePath());
}

bool Engine::initialize(QString* error) {
#if defined(SB_WEBVIEW2_STATIC)
    g_createEnv = &CreateCoreWebView2EnvironmentWithOptions;
    g_getVersion = &GetAvailableCoreWebView2BrowserVersionString;
#else
    HMODULE mod = LoadLibraryW(L"WebView2Loader.dll");
    if (!mod) {
        if (error) *error = tr("WebView2Loader.dll is missing next to SearchBrowser.exe.");
        return false;
    }
    g_createEnv = reinterpret_cast<CreateEnvFn>(GetProcAddress(mod, "CreateCoreWebView2EnvironmentWithOptions"));
    g_getVersion = reinterpret_cast<GetVersionFn>(GetProcAddress(mod, "GetAvailableCoreWebView2BrowserVersionString"));
    if (!g_createEnv) {
        if (error) *error = tr("WebView2Loader.dll is invalid.");
        return false;
    }
#endif
    LPWSTR ver = nullptr;
    if (g_getVersion && SUCCEEDED(g_getVersion(nullptr, &ver)) && ver) {
        m_runtimeVersion = take(ver);
    } else {
        if (error) *error = tr("The Microsoft Edge WebView2 Runtime is not installed.\n"
                               "Get it from https://developer.microsoft.com/microsoft-edge/webview2/");
        return false;
    }
    return true;
}

ICoreWebView2Environment* Engine::environmentIfReady(const QString& profileId) const {
    auto it = m_envs.constFind(profileId);
    return it == m_envs.constEnd() ? nullptr : it->env.get();
}

void Engine::withEnvironment(const QString& profileId, EnvCallback callback) {
    EnvState& st = m_envs[profileId];
    if (st.env) { callback(st.env.get()); return; }
    st.waiting.push_back(std::move(callback));
    if (st.creating) return;
    st.creating = true;

    // Lean defaults: no background networking chatter, overlay scrollbars.
    QString args = "--disable-background-networking --enable-features=OverlayScrollbar,msOverlayScrollbarWinStyle";
    if (!m_extraArgs.isEmpty()) args += ' ' + m_extraArgs;

    auto opts = ComPtr<ICoreWebView2EnvironmentOptions>::attach(new EnvOptions(w(args), m_extensions));
    const std::wstring dir = w(profileDir(profileId));

    HRESULT hr = g_createEnv(nullptr, dir.c_str(), opts.get(),
        cb<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this, profileId](HRESULT res, ICoreWebView2Environment* env) -> HRESULT {
                EnvState& s = m_envs[profileId];
                s.creating = false;
                if (FAILED(res) || !env) {
                    qWarning() << "WebView2 environment failed for profile" << profileId << Qt::hex << res;
                    s.waiting.clear();
                    return S_OK;
                }
                s.env = ComPtr<ICoreWebView2Environment>(env);
                auto waiting = std::move(s.waiting);
                s.waiting.clear();
                for (auto& fn : waiting) fn(env);
                return S_OK;
            }).get());
    if (FAILED(hr)) {
        qWarning() << "CreateCoreWebView2EnvironmentWithOptions failed" << Qt::hex << hr;
        st.creating = false;
        st.waiting.clear();
    }
}

} // namespace sb
