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

// The 4-step Atlas welcome tour: a 600 x 500 white 12px card over the slate backdrop, skippable at every step.
//   1 Welcome + quick Firefox / Chrome / Edge import (bookmarks, history, open tabs)
//   2 Your layout: mode (live preview), sidebar style (Expanded 248px / Compact 52px) and Space tint
//   3 Smart features: Top-Bar Mini Media Player, Built-in Ad & Tracker Shield, tab sleeping, hover previews
//   4 The best of Atlas (bento of the headline features)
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
    void sidebarStyleChosen(bool compact);                // Expanded 248px (false) / Compact 52px icon rail (true)
    void tintChosen(int index);                           // index into Theme::spaceTints(), -1 = default white
    // "enableMiniMediaPlayer" | "adShield" | "tabSleep" | "tabPreviews"; the dialog has already stored the value.
    void smartFeatureToggled(const QString& key, bool on);
    void importRequested(const QList<sb::OnboardingDialog::ImportChoice>& choices);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;

private:
    QWidget* buildModes(const QString& currentMode);
    QWidget* buildImport(const QList<Browser>& browsers);
    QWidget* buildFeatures();
    QWidget* buildSmart();
    QWidget* buildStyleAndTint();
    class SegmentedControl* m_style = nullptr;
    QWidget* m_tintRow = nullptr;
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
