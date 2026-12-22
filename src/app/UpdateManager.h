#pragma once
#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;

namespace sb {

// Updates for Atlas Redesign: the highest "redesign-vX.Y.Z" release on GitHub, only when it is newer than this build
// (asset Atlas-Redesign-X.Y.Z-Setup.exe). An older or equal build is never offered, staged or installed.
//
//   1. Checks shortly after start-up and every 6 hours (Settings > Updates can turn checking off).
//   2. A newer build shows an in-browser notice: version, short release notes, the date it will install itself, and
//      Update now / Later.
//   3. Later: nothing happens until the deadline (3 days after Atlas first saw that build). Then the installer is
//      downloaded and *staged* quietly. Atlas never restarts on its own.
//   4. The staged installer runs silently the next time Atlas starts (before any window opens) and reopens Atlas.
//      Browser data, sessions and settings live outside the install folder, so they are untouched.
class UpdateManager : public QObject {
    Q_OBJECT
public:
    struct Info {
        QString commit;          // full sha of the build
        QString version;         // "0.5.0 (abc1234)"
        QString versionNumber;   // "0.5.0"
        QString notes;           // first lines of the commit message
        QUrl installerUrl;
        QString sha256;          // from the release asset digest when GitHub provides it
        QDateTime deadline;
    };

    explicit UpdateManager(QObject* parent = nullptr);
    void start();
    void checkNow(bool userInitiated = false);
    bool hasUpdate() const { return !m_info.commit.isEmpty(); }
    const Info& info() const { return m_info; }

    void updateNow();                   // download, then install and reopen Atlas (asks MainWindow to save first)
    void later();                       // dismiss until the deadline
    static QString buildCommit();
    // main(): if a staged installer is waiting, start it silently and return true (the app then exits).
    static bool applyStagedUpdate();

signals:
    void updateAvailable();             // show the notice
    void upToDate(bool userInitiated);
    void checkFailed(const QString& error, bool userInitiated);
    void downloadProgress(qint64 received, qint64 total);
    void readyToInstall();              // updateNow(): installer verified, MainWindow saves and quits
    void staged();                      // deadline passed: installer staged for the next start
    void failed(const QString& error);

private:
    void download(bool installImmediately);
    void fetchNotes();
    void tick();
    QNetworkAccessManager* m_net = nullptr;
    QTimer m_timer;
    Info m_info;
    bool m_downloading = false;
};

} // namespace sb
