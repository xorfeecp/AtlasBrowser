#include "app/Diagnostics.h"
#include "app/Paths.h"
#include "storage/Database.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QOperatingSystemVersion>
#include <QSysInfo>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>
#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#include <psapi.h>
#endif

namespace sb::Diagnostics {

namespace {
QString g_version, g_commit;
QHash<QString, QString>& context() { static QHash<QString, QString> c; return c; }
wchar_t g_crashDir[MAX_PATH] = {};
char g_header[1024] = {};

#ifdef _WIN32
// Runs on the crashing thread with a damaged process: no Qt, no allocation beyond the OS calls.
LONG WINAPI onCrash(EXCEPTION_POINTERS* ep) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t base[MAX_PATH + 64];
    wsprintfW(base, L"%s\\crash-%04d%02d%02d-%02d%02d%02d", g_crashDir, st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    wchar_t dmp[MAX_PATH + 80], json[MAX_PATH + 80];
    wsprintfW(dmp, L"%s.dmp", base);
    wsprintfW(json, L"%s.json", base);
    HANDLE f = CreateFileW(dmp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei{GetCurrentThreadId(), ep, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f, MiniDumpNormal, &mei, nullptr, nullptr);
        CloseHandle(f);
    }
    // Module + offset of the faulting address (no symbols, no data).
    char module[MAX_PATH] = "?";
    DWORD64 offset = 0;
    HMODULE mod = nullptr;
    void* addr = ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionAddress : nullptr;
    if (addr && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   reinterpret_cast<LPCSTR>(addr), &mod)) {
        char path[MAX_PATH];
        if (GetModuleFileNameA(mod, path, MAX_PATH)) {
            const char* slash = path;
            for (const char* p = path; *p; ++p) if (*p == '\\' || *p == '/') slash = p + 1;
            lstrcpynA(module, slash, MAX_PATH);
        }
        offset = DWORD64(reinterpret_cast<char*>(addr) - reinterpret_cast<char*>(mod));
    }
    char body[2048];
    wsprintfA(body, "{%s\"exceptionCode\":\"0x%08lX\",\"module\":\"%s\",\"offset\":\"0x%I64X\",\"time\":\"%04d-%02d-%02dT%02d:%02d:%02d\"}",
              g_header, ep && ep->ExceptionRecord ? ep->ExceptionRecord->ExceptionCode : 0UL, module, offset,
              st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    HANDLE j = CreateFileW(json, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (j != INVALID_HANDLE_VALUE) {
        DWORD w = 0;
        WriteFile(j, body, DWORD(lstrlenA(body)), &w, nullptr);
        CloseHandle(j);
    }
    return EXCEPTION_CONTINUE_SEARCH;       // let Windows Error Reporting do its usual thing too
}
#endif

void rebuildHeader() {
    QString h = QStringLiteral("\"app\":\"Atlas Redesign\",\"version\":\"%1\",\"commit\":\"%2\",").arg(g_version, g_commit.left(12));
    for (auto it = context().cbegin(); it != context().cend(); ++it)
        h += QStringLiteral("\"%1\":\"%2\",").arg(it.key(), QString(it.value()).remove('"').remove('\\'));
    const QByteArray b = h.toLatin1().left(int(sizeof g_header) - 1);
    memcpy(g_header, b.constData(), size_t(b.size()));
    g_header[b.size()] = 0;
}
} // namespace

void installCrashHandler(const QString& version, const QString& commit) {
    g_version = version;
    g_commit = commit;
    const QString dir = QDir::toNativeSeparators(Paths::crashDir());
    dir.left(MAX_PATH - 1).toWCharArray(g_crashDir);
    g_crashDir[std::min<int>(int(dir.size()), MAX_PATH - 1)] = 0;
    rebuildHeader();
#ifdef _WIN32
    SetUnhandledExceptionFilter(onCrash);
#endif
}

void setContext(const QString& key, const QString& value) {
    context().insert(key, value);
    rebuildHeader();
}

bool crashReportsAllowed() { return Database::setting("privacy.crashReports", false).toBool(); }
void setCrashReportsAllowed(bool on) { Database::setSetting("privacy.crashReports", on); }
bool perfDiagnosticsAllowed() { return Database::setting("privacy.perfDiagnostics", false).toBool(); }
void setPerfDiagnosticsAllowed(bool on) { Database::setSetting("privacy.perfDiagnostics", on); }

QStringList pendingCrashRecords() {
    QDir d(Paths::crashDir());
    QStringList out;
    for (const QFileInfo& fi : d.entryInfoList({"crash-*.json"}, QDir::Files, QDir::Time)) out << fi.absoluteFilePath();
    return out;
}

QJsonObject readRecord(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

void dismissRecord(const QString& path) {
    QFile::remove(path);
    QString dmp = path;
    dmp.chop(5);
    QFile::remove(dmp + ".dmp");
}

QString issueUrlFor(const QJsonObject& record) {
    QJsonObject r = record;
    if (perfDiagnosticsAllowed()) r.insert("environment", environmentSnapshot());
    QUrl u("https://github.com/xorfeecp/SearchBrowser/issues/new");
    QUrlQuery q;
    q.addQueryItem("title", QStringLiteral("Crash report: Atlas Redesign %1").arg(r.value("version").toString()));
    q.addQueryItem("body", QStringLiteral("Atlas crashed. This record has no browsing data.\n\n```json\n%1\n```\n")
                               .arg(QString::fromUtf8(QJsonDocument(r).toJson(QJsonDocument::Indented))));
    u.setQuery(q);
    return u.toString(QUrl::FullyEncoded);
}

QJsonObject environmentSnapshot() {
    QJsonObject o{{"os", QSysInfo::prettyProductName()}, {"arch", QSysInfo::currentCpuArchitecture()},
                  {"cores", QThread::idealThreadCount()}, {"version", g_version}};
#ifdef _WIN32
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    if (GlobalMemoryStatusEx(&ms)) o.insert("ramMb", qint64(ms.ullTotalPhys / (1024 * 1024)));
#endif
    for (auto it = context().cbegin(); it != context().cend(); ++it) o.insert(it.key(), it.value());
    return o;
}

} // namespace sb::Diagnostics
