#pragma once
#include "app/Edition.h"
#include "ui/OnboardingDialog.h"
#include "ui/Theme.h"
#include <QDialog>
#include <QList>

class QStackedWidget;
class QLabel;
class QPushButton;
class QCheckBox;

namespace sb {

class OptionCard;
class MockPalette;

// Atlas setup, shown before the browser window exists on first run (and from Settings > Replay tour).
//
//   Welcome          presentation; optional "bring my bookmarks" choice; Get Started / Skip
//   Tour 1 / 2       "Meet your workspace": Spaces vs Profiles, split view (presentation)
//   Tour 2 / 2       "Do more, right from Atlas": an interactive Ctrl+K try-out (press it here, type @gh ...)
//   Mode             Minimal / Balanced (recommended) / Premium, with a hardware note; never blocks Premium
//   Appearance       System / Light / Dark
//   Personalise      Premium only, optional: theme preset, accent, tab position, New Tab layout and widgets
// Skip jumps straight to the mode choice (the one decision Atlas needs); closing the window keeps the recommended mode.
class SetupFlow : public QDialog {
    Q_OBJECT
public:
    enum class Purpose { FirstRun, ReplayTour };
    SetupFlow(Purpose purpose, QWidget* parent = nullptr);

    Edition chosenEdition() const { return m_edition; }
    Theme::Mode chosenAppearance() const { return m_appearance; }
    QList<OnboardingDialog::ImportChoice> importChoices() const { return m_imports; }

    // First run: runs the flow and applies edition + appearance (+ Premium options). Returns the import choices.
    static QList<OnboardingDialog::ImportChoice> runFirstRun();
    int pageCount() const { return Count; }
    void showPageForTest(int page) { goTo(page); }       // CI smoke test: render every page

protected:
    void paintEvent(QPaintEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;

private:
    QWidget* pageWelcome();
    QWidget* pageTourWorkspace();
    QWidget* pageTourPalette();
    QWidget* pageMode();
    QWidget* pageAppearance();
    QWidget* pagePersonalise();
    void goTo(int page);
    void next();
    void back();
    void finish();
    void updateChrome();
    void refreshModeNote();

    enum Page { Welcome, TourWorkspace, TourPalette, Mode, Appearance, Personalise, Count };
    Purpose m_purpose;
    QStackedWidget* m_pages = nullptr;
    QWidget* m_card = nullptr;
    QLabel* m_caption = nullptr;
    QWidget* m_dotsBox = nullptr;
    QPushButton* m_back = nullptr;
    QPushButton* m_skip = nullptr;
    QPushButton* m_next = nullptr;
    QLabel* m_modeNote = nullptr;
    QList<OptionCard*> m_modeCards;
    QList<OptionCard*> m_appearanceCards;
    MockPalette* m_mock = nullptr;
    QLabel* m_paletteHint = nullptr;
    int m_page = 0;
    Edition m_edition = Edition::Balanced;
    Theme::Mode m_appearance = Theme::Mode::System;
    QList<OnboardingDialog::ImportChoice> m_imports;
    QList<QCheckBox*> m_importBoxes;
    QPoint m_drag;
    // Personalise (Premium)
    QString m_preset = "atlas";
    QString m_accent;
    bool m_topTabs = false;
    QString m_ntpLayout = "standard";
};

} // namespace sb
