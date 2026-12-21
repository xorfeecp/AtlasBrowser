#pragma once
#include <QDialog>
#include <QJsonArray>
#include <QUrl>
#include <functional>

class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QStackedWidget;
class QLabel;
class QComboBox;
class QPlainTextEdit;
class QButtonGroup;

namespace sb {

// Library (Ctrl+Shift+O, and from Ctrl+K): bookmarks, history, downloads, notes, saved sessions and collections in
// one window. What each page offers follows the mode:
//   Minimal   folders, search, favourites, recent; history search; downloads list with pause / resume / cancel / open
//   Balanced  + tags and collections, download categories, search and history
//   Premium   + filters by source and date, bulk delete, download previews
class LibraryWindow : public QDialog {
    Q_OBJECT
public:
    explicit LibraryWindow(QWidget* parent);
    void showPage(const QString& page);           // bookmarks | history | downloads | notes | sessions | collections
    std::function<QPair<QString, QUrl>()> currentPage;   // (title, url) of the active tab, for "Add current page"
    void refreshDownloads();

signals:
    void openUrl(const QUrl& url, bool background);
    void restoreSession(const QJsonArray& tabs, const QString& name);
    void saveSessionRequested(const QString& name);

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;

private:
    QWidget* bookmarksPage();
    QWidget* historyPage();
    QWidget* downloadsPage();
    QWidget* notesPage();
    QWidget* sessionsPage();
    QWidget* collectionsPage();
    void loadBookmarks();
    void loadHistory();
    void loadNotes();
    void loadSessions();
    void loadCollections();
    void loadCollectionItems();
    void downloadMenu(QListWidgetItem* it, const QPoint& at);

    QStackedWidget* m_stack = nullptr;
    QButtonGroup* m_nav = nullptr;
    QStringList m_keys;
    // bookmarks
    QLineEdit* m_bmSearch = nullptr;
    QComboBox* m_bmFolder = nullptr;
    QComboBox* m_bmView = nullptr;
    QListWidget* m_bmList = nullptr;
    // history
    QLineEdit* m_hSearch = nullptr;
    QComboBox* m_hRange = nullptr;
    QListWidget* m_hList = nullptr;
    // downloads
    QLineEdit* m_dSearch = nullptr;
    QComboBox* m_dKind = nullptr;
    QListWidget* m_dList = nullptr;
    QLabel* m_dPreview = nullptr;
    // notes
    QListWidget* m_nList = nullptr;
    QLineEdit* m_nTitle = nullptr;
    QPlainTextEdit* m_nBody = nullptr;
    QString m_noteId;
    bool m_loadingNote = false;
    // sessions
    QListWidget* m_sList = nullptr;
    // collections
    QListWidget* m_cList = nullptr;
    QListWidget* m_cItems = nullptr;
    QPoint m_drag;
};

} // namespace sb
