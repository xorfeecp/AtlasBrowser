#pragma once
#include "features/FirefoxImporter.h"
#include <QFrame>

class QComboBox;
class QLabel;
class QProgressBar;
class QPushButton;

namespace sb {

class ToggleSwitch;

// The "Import from Firefox" card, shared by the Settings > Import Data page and the first-run dialog.
// It only collects choices and shows progress; MainWindow does the actual import.
class FirefoxImportCard : public QFrame {
    Q_OBJECT
public:
    explicit FirefoxImportCard(const FirefoxImporter::Detection& det, QWidget* parent = nullptr);
    FirefoxImporter::Options options() const;

public Q_SLOTS:
    void setProgress(const QString& text, int percent);
    void importFinished(const QString& summary);

Q_SIGNALS:
    void importRequested(const sb::FirefoxImporter::Options& opts);

private:
    QComboBox* m_fxProfile;
    QComboBox* m_target;
    ToggleSwitch* m_sessions;
    ToggleSwitch* m_bookmarks;
    ToggleSwitch* m_cookies;
    ToggleSwitch* m_logins;
    QProgressBar* m_bar;
    QLabel* m_status;
    QPushButton* m_import;
    QList<ToggleSwitch*> m_all;
};

} // namespace sb
