#include "InstanceLock.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QThread>

#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <iterator>
#else
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#endif

namespace atlas {

namespace {
constexpr qint64 kGate = 0;
constexpr qint64 kClassicRange = 100;
constexpr qint64 kRedesignRange = 200;
qint64 rangeOf(InstanceLock::Build b) { return b == InstanceLock::Build::Classic ? kClassicRange : kRedesignRange; }
}

InstanceLock::~InstanceLock() { release(); }

QString InstanceLock::lockFilePath(const QString& dataRoot) {
    return QDir(dataRoot).filePath(QStringLiteral("atlas.instance.lock"));
}

QString InstanceLock::buildName(Build b) {
    return b == Build::Classic ? QStringLiteral("Atlas") : QStringLiteral("Atlas Redesign");
}

#ifdef _WIN32
bool InstanceLock::lockRange(qint64 offset, bool exclusive, bool wait) {
    OVERLAPPED ov{};
    ov.Offset = DWORD(offset & 0xFFFFFFFF);
    ov.OffsetHigh = DWORD(offset >> 32);
    DWORD flags = LOCKFILE_FAIL_IMMEDIATELY | (exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0);
    QElapsedTimer t;
    t.start();
    for (;;) {
        if (LockFileEx(HANDLE(m_file), flags, 0, 1, 0, &ov)) return true;
        if (!wait || t.elapsed() > 4000) return false;
        QThread::msleep(15);
    }
}
void InstanceLock::unlockRange(qint64 offset) {
    OVERLAPPED ov{};
    ov.Offset = DWORD(offset & 0xFFFFFFFF);
    ov.OffsetHigh = DWORD(offset >> 32);
    UnlockFileEx(HANDLE(m_file), 0, 1, 0, &ov);
}
#else
// Linux (unit tests only): open-file-description locks conflict between two opens even inside one process,
// like Windows handle locks do.
bool InstanceLock::lockRange(qint64 offset, bool exclusive, bool wait) {
    struct flock fl{};
    fl.l_type = exclusive ? F_WRLCK : F_RDLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = offset;
    fl.l_len = 1;
    QElapsedTimer t;
    t.start();
    for (;;) {
        if (fcntl(m_fd, F_OFD_SETLK, &fl) == 0) return true;
        if (!wait || t.elapsed() > 4000) return false;
        QThread::msleep(15);
    }
}
void InstanceLock::unlockRange(qint64 offset) {
    struct flock fl{};
    fl.l_type = F_UNLCK;
    fl.l_whence = SEEK_SET;
    fl.l_start = offset;
    fl.l_len = 1;
    fcntl(m_fd, F_OFD_SETLK, &fl);
}
#endif

InstanceLock::Result InstanceLock::acquire(const QString& dataRoot, Build me, bool checkLegacy) {
    release();
    QDir().mkpath(dataRoot);
    const QString path = lockFilePath(dataRoot);
#ifdef _WIN32
    HANDLE h = CreateFileW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()), GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        m_error = QStringLiteral("Can't open %1 (error %2)").arg(path).arg(GetLastError());
        return Result::Error;
    }
    m_file = h;
#else
    m_fd = ::open(QFile::encodeName(path).constData(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (m_fd < 0) {
        m_error = QStringLiteral("Can't open %1 (errno %2)").arg(path).arg(errno);
        return Result::Error;
    }
#endif
    if (!lockRange(kGate, true, true)) {
        m_error = QStringLiteral("Timed out waiting for the Atlas data lock");
        release();
        return Result::Error;
    }
    const Build other = me == Build::Classic ? Build::Redesign : Build::Classic;
    Result result = Result::Acquired;
    if (lockRange(rangeOf(other), true, false)) {
        unlockRange(rangeOf(other));        // nobody of the other build is running
    } else {
        result = Result::OtherBuildRunning;
    }
    if (result == Result::Acquired) {
        if (lockRange(rangeOf(me), false, false)) {
            m_myRange = rangeOf(me);
            m_held = true;
        } else {
            result = Result::Error;
            m_error = QStringLiteral("Couldn't take the shared Atlas data lock");
        }
    }
    unlockRange(kGate);
    if (result == Result::Acquired && checkLegacy) {
#ifdef _WIN32
        wchar_t buf[MAX_PATH * 2] = {};
        GetModuleFileNameW(nullptr, buf, DWORD(std::size(buf)));
        if (legacyProcessRunning(QString::fromWCharArray(buf))) result = Result::LegacyRunning;
#endif
    }
    if (result != Result::Acquired) release();
    return result;
}

void InstanceLock::release() {
#ifdef _WIN32
    if (m_file) {
        if (m_myRange >= 0) unlockRange(m_myRange);
        CloseHandle(HANDLE(m_file));
        m_file = nullptr;
    }
#else
    if (m_fd >= 0) {
        if (m_myRange >= 0) unlockRange(m_myRange);
        ::close(m_fd);
        m_fd = -1;
    }
#endif
    m_myRange = -1;
    m_held = false;
}

#ifdef _WIN32
static QString processPath(DWORD pid) {
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return {};
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD n = DWORD(std::size(buf));
    QString out;
    if (QueryFullProcessImageNameW(p, 0, buf, &n)) out = QString::fromWCharArray(buf, int(n));
    CloseHandle(p);
    return out;
}

template <typename Fn>
static void forEachProcess(Fn fn) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof pe;
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe))
        if (!fn(pe)) break;
    CloseHandle(snap);
}
#endif

bool InstanceLock::legacyProcessRunning(const QString& ownExePath) {
#ifdef _WIN32
    bool found = false;
    const DWORD self = GetCurrentProcessId();
    const QString own = QFileInfo(ownExePath).canonicalFilePath();
    forEachProcess([&](const PROCESSENTRY32W& pe) {
        const QString name = QString::fromWCharArray(pe.szExeFile);
        if (pe.th32ProcessID == self) return true;
        if (name.compare(QLatin1String("Atlas.exe"), Qt::CaseInsensitive) != 0 &&
            name.compare(QLatin1String("SearchBrowser.exe"), Qt::CaseInsensitive) != 0) return true;
        const QString path = processPath(pe.th32ProcessID);
        if (!own.isEmpty() && QFileInfo(path).canonicalFilePath() == own) return true;
        found = true;
        return false;
    });
    return found;
#else
    Q_UNUSED(ownExePath);
    return false;
#endif
}

#ifdef _WIN32
struct FindWin { DWORD pid; HWND hwnd; };
static BOOL CALLBACK findTopLevel(HWND h, LPARAM lp) {
    auto* f = reinterpret_cast<FindWin*>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid == f->pid && IsWindowVisible(h) && !GetWindow(h, GW_OWNER)) { f->hwnd = h; return FALSE; }
    return TRUE;
}
#endif

bool InstanceLock::activateOtherBuild(Build other) {
#ifdef _WIN32
    const QStringList names = other == Build::Classic ? QStringList{"Atlas.exe", "SearchBrowser.exe"}
                                                      : QStringList{"AtlasBrowser-Redesign.exe"};
    bool done = false;
    forEachProcess([&](const PROCESSENTRY32W& pe) {
        const QString name = QString::fromWCharArray(pe.szExeFile);
        if (!names.contains(name, Qt::CaseInsensitive)) return true;
        FindWin f{pe.th32ProcessID, nullptr};
        EnumWindows(findTopLevel, LPARAM(&f));
        if (!f.hwnd) return true;
        if (IsIconic(f.hwnd)) ShowWindow(f.hwnd, SW_RESTORE);
        SetForegroundWindow(f.hwnd);
        done = true;
        return false;
    });
    return done;
#else
    Q_UNUSED(other);
    return false;
#endif
}

} // namespace atlas
