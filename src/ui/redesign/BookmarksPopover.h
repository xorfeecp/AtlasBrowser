#pragma once
#include "ui/Popovers.h"
#include <QPointer>
#include <QSet>
#include <QUrl>
#include <functional>

class QLineEdit;
class QTreeWidget;
class QTreeWidgetItem;
class QComboBox;
class QLabel;
class QPushButton;

namespace sb {

// Ctrl+Shift+B, the toolbar's bookmark button and the address bar's star: one popover over the one bookmark store
// (pins inside bookmark roots, see Workspace::bookmarks). Search, folders, open, rename, move, delete, new folder, and
// "this page" (add / rename / file / remove) at the top. Changes are written straight to the database.
class BookmarksPopover : public FloatCard {
    Q_OBJECT
public:
    explicit BookmarksPopover(QWidget* window);

    std::function<QUrl()> currentUrl;
    std::function<QString()> currentTitle;
    std::function<void(const QUrl&, bool newTab)> openUrl;
    std::function<void()> openLibrary;

    // anchorGlobal: the button or star it opens from; bounds: the browser window (the card stays inside it).
    void openAt(const QRect& anchorGlobal, const QRect& bounds);
    // Star: bookmark the current page (into Bookmarks) if it isn't yet, then open with its title ready to edit.
    void openForCurrentPage(const QRect& anchorGlobal, const QRect& bounds);

    QTreeWidget* tree() const { return m_tree; }    // smoke test
    int visibleBookmarkCount() const;              // smoke test: bookmark rows shown (search applied)

signals:
    void bookmarksChanged();                       // the star and the New Tab row refresh

protected:
    void keyPressEvent(QKeyEvent* e) override;

private:
    void rebuild();
    void refreshPageBox();
    void fillFolder(QTreeWidgetItem* parent, const QString& folderId, const QString& spaceId);
    void showMenu(QTreeWidgetItem* it, const QPoint& global);
    void reopen();
    QString spaceId() const;
    QString targetFolder(QTreeWidgetItem* it) const;   // folder to create in / move into

    QLabel* m_pageIcon = nullptr;
    QWidget* m_pageBox = nullptr;
    QPushButton* m_addPage = nullptr;
    QLineEdit* m_pageTitle = nullptr;
    QComboBox* m_pageFolder = nullptr;
    QPushButton* m_removePage = nullptr;
    QLineEdit* m_search = nullptr;
    QTreeWidget* m_tree = nullptr;
    QLabel* m_empty = nullptr;
    QString m_pagePinId;
    QSet<QString> m_open;                          // expanded folders (kept between openings)
    QRect m_anchor, m_bounds;
    bool m_inRebuild = false;
};

} // namespace sb
