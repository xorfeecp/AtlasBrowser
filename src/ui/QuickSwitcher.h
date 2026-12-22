#pragma once
#include "features/Commands.h"
#include <QAction>
#include <QLineEdit>
#include <QListWidget>
#include <QTimer>
#include <QWidget>

class QLabel;
class QToolButton;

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

// Tab-to-Search: typing a site keyword (youtube, amazon, github, wikipedia, reddit, google) and pressing Tab turns the
// field into a scoped "Search YouTube:" pill. Backspace on an empty field (or Esc) leaves the scope.
class TabToSearch : public QObject {
    Q_OBJECT
public:
    explicit TabToSearch(QLineEdit* edit);
    bool active() const { return !m_name.isEmpty(); }
    QString name() const { return m_name; }
    QUrl url(const QString& query) const;
    void clear();
    static bool lookup(const QString& keyword, QString* name, QString* tpl);
signals:
    void scopeChanged(bool active);
protected:
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    QLineEdit* m_edit;
    QLabel* m_pill = nullptr;
    QString m_name, m_tpl, m_placeholder;
};

// The address field. Lives in the sidebar (side-tabs mode) or the top bar.
class Omnibox : public QLineEdit {
    Q_OBJECT
public:
    explicit Omnibox(QWidget* parent = nullptr);
    void setTabsProvider(OpenTabsProvider p) { m_tabs = std::move(p); }
    void setCurrentUrl(const QUrl& url);      // shown when not editing
    void focusAndSelect();
    // Zoom pill inside the right edge of the bar ("80%"); hidden at 100%. autoFit = set by Auto-Fit, not by hand.
    void setZoom(double factor, bool autoFit);
    QRect zoomPillGlobalRect() const;
    void setTranslateVisible(bool on);        // page language differs from the reader's
    void setKeyVisible(bool on);              // the vault holds a login for this site
    void setBookmarked(bool on);              // filled star: the page is in Bookmarks
    bool isBookmarked() const { return m_bookmarked; }
    void setStarEnabled(bool on);             // Zen hides it
    QRect starGlobalRect() const;
    // "youtube.com" for https://m.youtube.com/watch?v=… (idle pill text; never truncates like "https://youtube.co")
    static QString rootDomain(const QString& host);

signals:
    void entryActivated(const sb::QuickEntry& entry, bool newTab);
    void zoomPillClicked();          // click: reset to 100%
    void zoomMenuRequested();        // right-click: the zoom popover (− / + / Fit)
    void translateClicked();
    void keyClicked();
    void boostClicked();
    void readerClicked();
    void paletteRequested();     // a click on the idle domain pill opens the Ctrl+K palette
    void copyCleanClicked();     // Copy Clean Link (Ctrl+Shift+C)
    void qrClicked();            // QR code popover for the current page
    void bookmarkClicked();      // the star: add / edit this page's bookmark

protected:
    void keyPressEvent(QKeyEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void focusInEvent(QFocusEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
    void resizeEvent(QResizeEvent*) override;

private:
    void layoutZoomPill();
    void showIdleText();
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
    QAction* m_copy = nullptr;
    QAction* m_qr = nullptr;
    QAction* m_translate = nullptr;
    QAction* m_key = nullptr;
    QAction* m_star = nullptr;
    bool m_bookmarked = false, m_starEnabled = true;
    bool m_wantTranslate = false, m_wantKey = false;
    TabToSearch* m_scope = nullptr;
    QToolButton* m_zoomPill = nullptr;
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
    QWidget* m_card = nullptr;
    QLineEdit* m_edit;
    QuickList* m_list;
    QTimer m_debounce;
    QStringList m_suggestions;
    OpenTabsProvider m_tabs;
    TabToSearch* m_scope = nullptr;
};

} // namespace sb
