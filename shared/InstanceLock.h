#pragma once
#include <QString>

namespace atlas {

// Shared-data lock between the two Atlas executables (the classic Atlas.exe and AtlasBrowser-Redesign.exe).
//
// Both builds read and write the same user data (%LOCALAPPDATA%\Atlas: browser.db and the WebView2 profile folders),
// so they must never run at the same time. Several processes of the *same* build are fine and expected (Atlas opens
// private windows and torn-off tabs as extra processes of itself), so this is a reader/writer style lock on one file,
// <data>\atlas.instance.lock, with one byte range per build:
//
//   gate  (offset 0)    taken exclusively for the few microseconds of the acquire sequence, so two builds starting
//                       at the same moment are serialised instead of both refusing;
//   range of my build   taken *shared*: any number of my own processes can hold it;
//   range of the other  probed with an exclusive try-lock: if that succeeds nobody of the other build is running.
//
// The OS drops every lock when a process exits or crashes, so a stale lock can never block a start.
// Older Atlas.exe builds that predate the lock are detected by process name (see legacyProcessRunning()).
class InstanceLock {
public:
    enum class Build { Classic, Redesign };
    enum class Result {
        Acquired,            // go ahead
        OtherBuildRunning,   // the other executable holds the data
        LegacyRunning,       // an Atlas.exe / SearchBrowser.exe without lock support is running
        Error                // the lock file could not be opened (we still refuse, to protect the data)
    };

    InstanceLock() = default;
    ~InstanceLock();
    InstanceLock(const InstanceLock&) = delete;
    InstanceLock& operator=(const InstanceLock&) = delete;

    // dataRoot: the shared data folder. checkLegacy: also look for running pre-lock builds by process name.
    Result acquire(const QString& dataRoot, Build me, bool checkLegacy = true);
    void release();
    bool held() const { return m_held; }
    QString errorString() const { return m_error; }

    static QString lockFilePath(const QString& dataRoot);
    static QString buildName(Build b);               // "Atlas" / "Atlas Redesign"
    // Running processes named Atlas.exe or SearchBrowser.exe other than this one and other than `ownExePath`.
    static bool legacyProcessRunning(const QString& ownExePath);
    // Best effort: bring a top-level window of the other build to the front (used by the "Show it" button).
    static bool activateOtherBuild(Build other);

private:
    bool lockRange(qint64 offset, bool exclusive, bool wait);
    void unlockRange(qint64 offset);
#ifdef _WIN32
    void* m_file = nullptr;           // HANDLE
#else
    int m_fd = -1;
#endif
    qint64 m_myRange = -1;
    bool m_held = false;
    QString m_error;
};

} // namespace atlas
