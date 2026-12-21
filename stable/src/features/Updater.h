#pragma once
#include <QObject>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;

namespace sb {

// Checks the GitHub "latest" release a while after start-up and every 6 h. The release notes name the commit it was
// built from; when that differs from this build's commit (SB_COMMIT) an "Update Ready" pill appears.
class Updater : public QObject {
    Q_OBJECT
public:
    explicit Updater(QObject* parent = nullptr);
    void start();
    void checkNow();
    static QString buildCommit();
signals:
    void updateAvailable(const QString& shortCommit, const QUrl& downloadUrl);
private:
    QNetworkAccessManager* m_net = nullptr;
    QTimer m_timer;
};

} // namespace sb
