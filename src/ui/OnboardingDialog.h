#pragma once
#include <QDialog>
#include <QList>
#include <QString>

class QStackedWidget;
class QLabel;
class QProgressBar;
class QPushButton;
class QCheckBox;

namespace sb {

class PillButton;

// The 4-step Atlas welcome tour: a 560 x 440 white 12px card over the slate backdrop.
//   1 Welcome · 2 Choose your mode (live preview behind the backdrop) · 3 Import your data (or do it later) · 4 Best features
// Shown on first run (hasCompletedOnboarding == false) and from Settings › General › Replay Welcome Tour.
class OnboardingDialog : public QDialog {
    Q_OBJECT
public:
    struct Browser {
        QString id;            // "firefox" | "chrome" | "edge"
        QString name;
        bool found = false;
        bool passwordsAndTabs = false;   // Firefox: every category; Chrome / Edge: bookmarks + history only
    };
    struct ImportChoice {
        QString browserId;
        bool bookmarks = false, history = false, passwords = false, tabs = false;
    };

    OnboardingDialog(const QList<Browser>& browsers, const QString& currentMode, QWidget* parent = nullptr);

    // Driven by MainWindow while "Import Selected" runs.
    void setImportProgress(const QString& text, int percent);
    void importFinished(int bookmarks, int passwords, const QString& note = {});

    static QString defaultMode() { return QStringLiteral("optimized"); }

signals:
    void modeChosen(const QString& mode);                 // "minimal" | "normal" | "optimized", applied live
    void importRequested(const QList<sb::OnboardingDialog::ImportChoice>& choices);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    QWidget* buildWelcome();
    QWidget* buildModes(const QString& currentMode);
    QWidget* buildImport(const QList<Browser>& browsers);
    QWidget* buildFeatures();
    void goTo(int step);
    void selectMode(const QString& mode, bool emitIt);
    QList<ImportChoice> choices() const;

    QStackedWidget* m_pages = nullptr;
    QList<QWidget*> m_dots;
    PillButton* m_back = nullptr;
    PillButton* m_next = nullptr;
    QPushButton* m_skip = nullptr;
    int m_step = 0;

    QString m_mode;
    QList<QWidget*> m_modeCards;
    bool m_modeApplied = false;

    struct Row { QString id; QCheckBox* bookmarks; QCheckBox* history; QCheckBox* passwords; QCheckBox* tabs; };
    QList<Row> m_rows;
    PillButton* m_importBtn = nullptr;
    PillButton* m_laterBtn = nullptr;
    QProgressBar* m_progress = nullptr;
    QLabel* m_importStatus = nullptr;
    bool m_importing = false;
};

} // namespace sb

Q_DECLARE_METATYPE(sb::OnboardingDialog::ImportChoice)
