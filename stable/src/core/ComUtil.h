#pragma once
// Tiny WRL-free COM helpers so the project builds with both MSVC and MinGW-w64.

#include <windows.h>
#include <objbase.h>
#include <atomic>
#include <functional>
#include <utility>
#include <QString>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonValue>

#include "WebView2.h"

namespace sb::com {

template <class T>
class ComPtr {
public:
    ComPtr() = default;
    ComPtr(std::nullptr_t) {}
    ComPtr(T* p) : p_(p) { if (p_) p_->AddRef(); }            // borrows + AddRef
    ComPtr(const ComPtr& o) : p_(o.p_) { if (p_) p_->AddRef(); }
    ComPtr(ComPtr&& o) noexcept : p_(o.p_) { o.p_ = nullptr; }
    ~ComPtr() { reset(); }

    ComPtr& operator=(const ComPtr& o) {
        if (this != &o) { T* old = p_; p_ = o.p_; if (p_) p_->AddRef(); if (old) old->Release(); }
        return *this;
    }
    ComPtr& operator=(ComPtr&& o) noexcept {
        if (this != &o) { reset(); p_ = o.p_; o.p_ = nullptr; }
        return *this;
    }

    static ComPtr attach(T* p) { ComPtr c; c.p_ = p; return c; } // takes ownership
    void reset() { if (p_) { p_->Release(); p_ = nullptr; } }
    T* get() const { return p_; }
    T* operator->() const { return p_; }
    T** put() { reset(); return &p_; }
    explicit operator bool() const { return p_ != nullptr; }

    template <class U>
    ComPtr<U> as() const {
        ComPtr<U> out;
        if (p_) p_->QueryInterface(__uuidof(U), reinterpret_cast<void**>(out.put()));
        return out;
    }

private:
    T* p_ = nullptr;
};

// Generic completion/event handler: implements one WebView2 handler interface
// by forwarding Invoke(...) to a std::function.
template <class I, class... Args>
class Callback final : public I {
public:
    using Fn = std::function<HRESULT(Args...)>;
    explicit Callback(Fn fn) : fn_(std::move(fn)) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return ++ref_; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG r = --ref_;
        if (r == 0) delete this;
        return r;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, __uuidof(I))) {
            *ppv = static_cast<I*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        return E_NOINTERFACE;
    }
    HRESULT STDMETHODCALLTYPE Invoke(Args... a) override { return fn_ ? fn_(a...) : S_OK; }

private:
    std::atomic<ULONG> ref_{1};
    Fn fn_;
};

template <class I, class M> struct InvokeTraits;
template <class I, class C, class... A>
struct InvokeTraits<I, HRESULT (STDMETHODCALLTYPE C::*)(A...)> { using type = Callback<I, A...>; };

// Usage: webview->add_X(com::cb<ICoreWebView2XEventHandler>([](auto*, auto*) { ... }).get(), &tok);
template <class I, class F>
ComPtr<I> cb(F&& f) {
    using C = typename InvokeTraits<I, decltype(&I::Invoke)>::type;
    return ComPtr<I>::attach(new C(std::forward<F>(f)));
}

inline QString take(LPWSTR s) {
    if (!s) return {};
    QString r = QString::fromWCharArray(s);
    CoTaskMemFree(s);
    return r;
}
inline QString str(LPCWSTR s) { return s ? QString::fromWCharArray(s) : QString(); }
inline std::wstring w(const QString& s) { return s.toStdWString(); }

inline LPWSTR dup(const std::wstring& s) {
    const size_t bytes = (s.size() + 1) * sizeof(wchar_t);
    auto* out = static_cast<LPWSTR>(CoTaskMemAlloc(bytes));
    if (out) memcpy(out, s.c_str(), bytes);
    return out;
}

// ExecuteScript returns JSON; decode a JSON scalar/object into a QJsonValue.
inline QJsonValue decodeScriptResult(const QString& json) {
    const auto doc = QJsonDocument::fromJson(("[" + json + "]").toUtf8());
    return doc.isArray() && !doc.array().isEmpty() ? doc.array().first() : QJsonValue();
}

} // namespace sb::com
