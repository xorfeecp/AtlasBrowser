#pragma once
#include "features/FirefoxImporter.h"
#include <QDialog>
#include <QTimer>
#include <QPointer>
#include <QUrl>

class QPlainTextEdit;
class QTableWidget;
class QComboBox;
class QLineEdit;
class QListWidget;
class QLabel;

class QStackedWidget;
class QPushButton;

namespace sb {

class WebView;
class FirefoxImportCard;
class ToggleSwitch;
class SegmentedControl;

// "Your own style for a site": per-domain CSS with live preview.
class CssEditorDialog : public QDialog {
    Q_OBJECT
public:
    CssEditorDialog(const QString& host, WebView* preview, QWidget* parent);
private:
    QString m_host;
    QPointer<WebView> m_preview;
    QPlainTextEdit* m_edit;
};

// Create / edit a Space: name, colour, profile.
class SpaceDialog : public QDialog {
    Q_OBJECT
public:
    SpaceDialog(const QString& spaceId, QWidget* parent);   // empty id = new space
    QString resultSpaceId() const { return m_spaceId; }
private:
    void accept() override;
    QString m_spaceId;
    QLineEdit* m_name;
    QComboBox* m_profile;
    QColor m_color;
};

// Frameless settings window: 180px nav rail + cards. Every control applies immediately (no OK / Cancel).
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent);
    // Pages by key: "general", "mode", "appearance", "search", "privacy", "spaces", "extensions", "downloads",
    // "performance", "intelligence", "shortcuts", "import", "data", "updates", "diagnostics".
    void openPage(const QString& key);
signals:
    void modeSwitchRequested(int edition);         // Settings > Atlas Mode (MainWindow asks, then restarts)
    void checkUpdatesRequested();
    void diagnosticsRequested();
    void restartRequested();
    void layoutSettingsChanged();
    void replayTourRequested();
    void loadExtensionRequested(const QString& folder);
    void openUrlRequested(const QUrl& url);      // e.g. an extension's options page, opened after the dialog closes
    void firefoxImportRequested(const sb::FirefoxImporter::Options& opts, sb::FirefoxImportCard* card);
protected:
    void mousePressEvent(QMouseEvent*) override;
    void showEvent(QShowEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void done(int r) override { if (m_applyTimer.isActive()) { m_applyTimer.stop(); apply(); } QDialog::done(r); }
private:
    void apply();                    // write every control to storage (debounced)
    void changed() { m_applyTimer.start(); }
    QWidget* generalPage();
    QWidget* searchPage();
    QWidget* privacyPage();
    QWidget* profilesPage();
    QWidget* importPage();
    QWidget* appearancePage();
    QWidget* shortcutsPage();
    QWidget* extensionsPage();
    void reloadExtensions();
    // redesign pages (ui/redesign/SettingsRedesign.cpp)
    QWidget* modePage();
    QWidget* themeCard();
    QWidget* toolbarPage();
    QWidget* performancePage();
    QWidget* downloadsPage();
    QWidget* intelligencePage();
    QWidget* dataPage();
    QWidget* updatesPage();
    QWidget* privacyExtras();
    void filterNav(const QString& text);
    QStackedWidget* m_stack = nullptr;
    QList<QPushButton*> m_navButtons;
    QStringList m_navKeys;
    QStringList m_navText;                          // every label on each page, for the search box
    QWidget* m_extList = nullptr;
    QLabel* m_extNote = nullptr;

    QTimer m_applyTimer;
    bool m_loading = true;
    SegmentedControl* m_theme = nullptr;
    SegmentedControl* m_suspend = nullptr;
    SegmentedControl* m_feed = nullptr;
    ToggleSwitch* m_mica = nullptr;
    ToggleSwitch* m_restore = nullptr;
    SegmentedControl* m_layout = nullptr;     // sidebar / icons only / tabs on top
    SegmentedControl* m_wall = nullptr;
    SegmentedControl* m_autoClose = nullptr;
    ToggleSwitch* m_letters = nullptr;
    ToggleSwitch* m_autoPip = nullptr;
    QLineEdit* m_translateLang = nullptr;
    QLineEdit* m_translateTpl = nullptr;
    ToggleSwitch* m_adblock = nullptr;
    QPlainTextEdit* m_lists = nullptr;
    QLineEdit* m_browserArgs = nullptr;
    QListWidget* m_profiles = nullptr;
};

} // namespace sb
