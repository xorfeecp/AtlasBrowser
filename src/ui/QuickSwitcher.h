#pragma once
#include "features/Commands.h"
#include <QAction>
#include <QLineEdit>
#include <QListWidget>
#include <QTimer>
#include <QWidget>

namespace sb {

// Results list shared by the omnibox popup and the Ctrl+K quick switcher.
class QuickList : public QListWidget {
    Q_OBJECT
public:
    explicit QuickList(QWidget* parent = nullptr);
    void setEntries(const QList<QuickEntry>& entries);
    QuickEntry entry(int row) const;
    void setSections(bool on) { m_sections = on; }   // group rows under small uppercase headers
    void step(int delta);
    int contentHeight() const;     // sum of the row heights (headers 30px, rows 38px)
private:
    QList<QuickEntry> m_entries;
    QList<int> m_rows;             // list row -> entry index (-1 = section header)
    bool m_sections = false;
};

// The address field. Lives in the sidebar (side-tabs mode) or the top bar.
class Omnibox : public QLineEdit {
    Q_OBJECT
public:
    explicit Omnibox(QWidget* parent = nullptr);
    void setTabsProvider(OpenTabsProvider p) { m_tabs = std::move(p); }
    void setCurrentUrl(const QUrl& url);      // shown when not editing
    void focusAndSelect();

signals:
    void entryActivated(const sb::QuickEntry& entry, bool newTab);
    void boostClicked();
    void readerClicked();
    void paletteRequested();     // a click on the idle domain pill opens the Ctrl+K palette

protected:
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void focusInEvent(QFocusEvent*) override;
    void focusOutEvent(QFocusEvent*) override;

private:
    void refresh();
    void positionPopup();
    void activate(bool newTab);

    QWidget* m_popupWin = nullptr;
    QuickList* m_list = nullptr;
    QTimer m_debounce;
    QStringList m_suggestions;
    QUrl m_url;
    OpenTabsProvider m_tabs;
    QAction* m_lock = nullptr;
    QAction* m_boost = nullptr;
    QAction* m_reader = nullptr;
};

// Centered Ctrl+K modal.
class CommandPalette : public QWidget {
    Q_OBJECT
public:
    explicit CommandPalette(QWidget* owner);
    void setTabsProvider(OpenTabsProvider p) { m_tabs = std::move(p); }
    void open(const QString& initial = {});

signals:
    void entryActivated(const sb::QuickEntry& entry, bool newTab);

protected:
    bool eventFilter(QObject* o, QEvent* e) override;
    void paintEvent(QPaintEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    void refresh();
    void fitToContent();
    QWidget* m_owner;
    QLineEdit* m_edit;
    QuickList* m_list;
    QTimer m_debounce;
    QStringList m_suggestions;
    OpenTabsProvider m_tabs;
};

} // namespace sb
