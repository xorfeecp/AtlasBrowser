#include "ui/redesign/BookmarksPopover.h"
#include "features/FaviconCache.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include "ui/Modal.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

namespace sb {

namespace {
enum Role { KindRole = Qt::UserRole + 1, IdRole, UrlRole };
enum Kind { FolderKind = 1, BookmarkKind = 2 };

// A tree that reports which mouse button opened an item (middle click = new tab).
class BmTree : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;
    Qt::MouseButton lastButton = Qt::LeftButton;
    Qt::KeyboardModifiers lastMods;
protected:
    void mousePressEvent(QMouseEvent* e) override {
        lastButton = e->button();
        lastMods = e->modifiers();
        QTreeWidget::mousePressEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if (e->button() == Qt::MiddleButton) {
            if (auto* it = itemAt(e->position().toPoint())) Q_EMIT itemClicked(it, 0);
            return;
        }
        QTreeWidget::mouseReleaseEvent(e);
    }
};

bool bookmarkable(const QUrl& u) { return u.scheme() == "http" || u.scheme() == "https" || u.scheme() == "file"; }
} // namespace

BookmarksPopover::BookmarksPopover(QWidget* window) : FloatCard(window, 360, true) {
    auto* th = Theme::instance();
    setCardMargins(14, 12, 14, 12);
    body()->setSpacing(8);

    // Header: "Bookmarks"  [x]
    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("Bookmarks"), this);
    title->setFont(th->uiFont(15, QFont::DemiBold));
    head->addWidget(title, 1);
    auto* close = new QToolButton(this);
    close->setObjectName("Chrome");
    close->setIcon(th->glyph(Theme::Close, 14, th->text2()));
    close->setFixedSize(28, 28);
    close->setToolTip(tr("Close"));
    close->setAccessibleName(tr("Close bookmarks"));
    connect(close, &QToolButton::clicked, this, &QWidget::hide);
    head->addWidget(close);
    body()->addLayout(head);

    // This page: add, or (when it is bookmarked) its title, folder and Remove.
    m_addPage = new QPushButton(th->glyph(Theme::Star, 14, th->accent()), tr("  Bookmark this page"), this);
    m_addPage->setObjectName("Flat");
    m_addPage->setStyleSheet(QString("color:%1;").arg(th->accent().name()));
    connect(m_addPage, &QPushButton::clicked, this, [this] {
        const QUrl u = currentUrl ? currentUrl() : QUrl();
        if (!bookmarkable(u)) return;
        auto* ws = Workspace::instance();
        const QString t = currentTitle ? currentTitle() : QString();
        ws->addBookmark(spaceId(), t.isEmpty() ? u.host() : t, u.toString());
        emit bookmarksChanged();
        rebuild();
        m_pageTitle->setFocus();
        m_pageTitle->selectAll();
    });
    body()->addWidget(m_addPage);

    m_pageBox = new QWidget(this);
    auto* pb = new QVBoxLayout(m_pageBox);
    pb->setContentsMargins(10, 8, 10, 8);
    pb->setSpacing(6);
    m_pageBox->setObjectName("BmPage");
    m_pageBox->setStyleSheet(QString("#BmPage{background:%1;border-radius:10px;}").arg(th->fill().name(QColor::HexArgb)));
    auto* row1 = new QHBoxLayout;
    m_pageIcon = new QLabel(m_pageBox);
    m_pageIcon->setPixmap(th->glyph(Theme::Star, 16, th->accent()).pixmap(16, 16));
    row1->addWidget(m_pageIcon);
    m_pageTitle = new QLineEdit(m_pageBox);
    m_pageTitle->setObjectName("Search");
    m_pageTitle->setAccessibleName(tr("Bookmark name"));
    connect(m_pageTitle, &QLineEdit::editingFinished, this, [this] {
        auto* ws = Workspace::instance();
        Pin p = ws->pin(m_pagePinId);
        const QString t = m_pageTitle->text().trimmed();
        if (p.id.isEmpty() || t.isEmpty() || t == p.title) return;
        p.title = t;
        ws->updatePin(p);
        emit bookmarksChanged();
        rebuild();
    });
    row1->addWidget(m_pageTitle, 1);
    pb->addLayout(row1);
    auto* row2 = new QHBoxLayout;
    auto* inLabel = new QLabel(tr("Folder"), m_pageBox);
    inLabel->setFont(th->uiFont(12));
    inLabel->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
    row2->addWidget(inLabel);
    m_pageFolder = new QComboBox(m_pageBox);
    m_pageFolder->setAccessibleName(tr("Bookmark folder"));
    connect(m_pageFolder, &QComboBox::activated, this, [this](int i) {
        auto* ws = Workspace::instance();
        Pin p = ws->pin(m_pagePinId);
        const QString f = m_pageFolder->itemData(i).toString();
        if (p.id.isEmpty() || f.isEmpty() || f == p.folderId) return;
        p.folderId = f;
        ws->updatePin(p);
        emit bookmarksChanged();
        rebuild();
    });
    row2->addWidget(m_pageFolder, 1);
    m_removePage = new QPushButton(tr("Remove"), m_pageBox);
    m_removePage->setObjectName("Flat");
    connect(m_removePage, &QPushButton::clicked, this, [this] {
        if (m_pagePinId.isEmpty()) return;
        Workspace::instance()->removePin(m_pagePinId);
        emit bookmarksChanged();
        rebuild();
    });
    row2->addWidget(m_removePage);
    pb->addLayout(row2);
    body()->addWidget(m_pageBox);

    m_search = new QLineEdit(this);
    m_search->setObjectName("Search");
    m_search->setPlaceholderText(tr("Search bookmarks…"));
    m_search->setClearButtonEnabled(true);
    m_search->addAction(th->glyph(Theme::Search, 14, th->muted()), QLineEdit::LeadingPosition);
    m_search->setAccessibleName(tr("Search bookmarks"));
    connect(m_search, &QLineEdit::textChanged, this, &BookmarksPopover::rebuild);
    connect(m_search, &QLineEdit::returnPressed, this, [this] {      // Enter opens the first match
        for (int i = 0; i < m_tree->topLevelItemCount(); ++i) {
            auto* it = m_tree->topLevelItem(i);
            if (it->data(0, KindRole).toInt() != BookmarkKind) continue;
            const QUrl u = it->data(0, UrlRole).toUrl();
            hide();
            if (openUrl) openUrl(u, QApplication::keyboardModifiers() & Qt::ControlModifier);
            return;
        }
    });
    body()->addWidget(m_search);

    auto* tree = new BmTree(this);
    m_tree = tree;
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(true);
    m_tree->setIndentation(16);
    m_tree->setIconSize({16, 16});
    m_tree->setFrameShape(QFrame::NoFrame);
    m_tree->setUniformRowHeights(true);
    m_tree->setMinimumHeight(120);
    m_tree->setMaximumHeight(340);
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setStyleSheet(QString("QTreeWidget{background:transparent;border:none;}"
                                  "QTreeWidget::item{height:28px;border-radius:7px;color:%1;}"
                                  "QTreeWidget::item:hover{background:%2;}"
                                  "QTreeWidget::item:selected{background:%3;color:%1;}")
                              .arg(th->text().name(), th->fill().name(QColor::HexArgb), th->accentSoft().name(QColor::HexArgb)));
    m_tree->setFont(th->uiFont(13));
    connect(m_tree, &QTreeWidget::itemClicked, this, [this, tree](QTreeWidgetItem* it, int) {
        if (!it) return;
        if (it->data(0, KindRole).toInt() == FolderKind) { it->setExpanded(!it->isExpanded()); return; }
        const QUrl u = it->data(0, UrlRole).toUrl();
        const bool newTab = tree->lastButton == Qt::MiddleButton || (tree->lastMods & Qt::ControlModifier);
        tree->lastButton = Qt::LeftButton;
        tree->lastMods = {};
        hide();
        if (openUrl && u.isValid()) openUrl(u, newTab);
    });
    auto keepOpen = [this] { Database::setSetting("bookmarks.popoverOpen", QStringList(m_open.begin(), m_open.end()).join(',')); };
    connect(m_tree, &QTreeWidget::itemExpanded, this, [this, keepOpen](QTreeWidgetItem* it) {
        if (m_inRebuild) return;
        m_open.insert(it->data(0, IdRole).toString());
        keepOpen();
    });
    connect(m_tree, &QTreeWidget::itemCollapsed, this, [this, keepOpen](QTreeWidgetItem* it) {
        if (m_inRebuild) return;
        m_open.remove(it->data(0, IdRole).toString());
        keepOpen();
    });
    connect(m_tree, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        showMenu(m_tree->itemAt(pos), m_tree->viewport()->mapToGlobal(pos));
    });
    body()->addWidget(m_tree);
    m_empty = new QLabel(this);
    m_empty->setWordWrap(true);
    m_empty->setFont(th->uiFont(12));
    m_empty->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    body()->addWidget(m_empty);

    auto* foot = new QHBoxLayout;
    auto* newFolder = new QPushButton(th->glyph(Theme::Folder, 14, th->text2()), tr("  New folder"), this);
    newFolder->setObjectName("Flat");
    connect(newFolder, &QPushButton::clicked, this, [this] {
        QTreeWidgetItem* cur = m_tree->currentItem();
        const QString parent = targetFolder(cur);
        hide();
        bool ok = false;
        const QString n = CustomModalDialog::getText(parentWidget(), tr("New folder"), tr("Folder name"), tr("New folder"), &ok, tr("Create"));
        if (ok && !n.trimmed().isEmpty()) {
            const PinFolder f = Workspace::instance()->addFolder(spaceId(), n.trimmed(), parent);
            m_open.insert(parent);
            m_open.insert(f.id);
            emit bookmarksChanged();
        }
        reopen();
    });
    foot->addWidget(newFolder);
    foot->addStretch(1);
    auto* all = new QPushButton(tr("All bookmarks"), this);
    all->setObjectName("Flat");
    connect(all, &QPushButton::clicked, this, [this] { hide(); if (openLibrary) openLibrary(); });
    foot->addWidget(all);
    body()->addLayout(foot);

    m_open = QSet<QString>();
    for (const QString& id : Database::setting("bookmarks.popoverOpen").toString().split(',', Qt::SkipEmptyParts)) m_open.insert(id);
}

QString BookmarksPopover::spaceId() const { return Workspace::instance()->currentSpaceId(); }

QString BookmarksPopover::targetFolder(QTreeWidgetItem* it) const {
    if (it && it->data(0, KindRole).toInt() == FolderKind) return it->data(0, IdRole).toString();
    if (it && it->parent()) return it->parent()->data(0, IdRole).toString();
    return Workspace::instance()->ensureBookmarksRoot(spaceId()).id;
}

void BookmarksPopover::openAt(const QRect& anchorGlobal, const QRect& bounds) {
    m_anchor = anchorGlobal;
    m_bounds = bounds;
    Workspace::instance()->ensureBookmarksRoot(spaceId());     // a place to put the first bookmark
    rebuild();
    adjustSize();
    const int pad = 14;                                        // FloatCard shadow margin
    const int cardW = width() - 2 * pad;
    QPoint card(anchorGlobal.right() - cardW + 8, anchorGlobal.bottom() + 8);
    if (bounds.isValid()) {
        card.setX(std::clamp(card.x(), bounds.left() + 6, std::max(bounds.left() + 6, bounds.right() - cardW - 6)));
        card.setY(std::min(card.y(), std::max(bounds.top() + 6, bounds.bottom() - (height() - 2 * pad) - 6)));
    }
    showAt(card);
    raise();
    activateWindow();
    m_search->setFocus();
}

void BookmarksPopover::openForCurrentPage(const QRect& anchorGlobal, const QRect& bounds) {
    const QUrl u = currentUrl ? currentUrl() : QUrl();
    auto* ws = Workspace::instance();
    if (bookmarkable(u) && ws->bookmarkForUrl(spaceId(), u).id.isEmpty()) {
        const QString t = currentTitle ? currentTitle() : QString();
        ws->addBookmark(spaceId(), t.isEmpty() ? u.host() : t, u.toString());
        emit bookmarksChanged();
    }
    openAt(anchorGlobal, bounds);
    if (m_pageBox->isVisible()) { m_pageTitle->setFocus(); m_pageTitle->selectAll(); }
}

void BookmarksPopover::reopen() {
    QTimer::singleShot(0, this, [this] { openAt(m_anchor, m_bounds); });
}

void BookmarksPopover::refreshPageBox() {
    auto* ws = Workspace::instance();
    const QUrl u = currentUrl ? currentUrl() : QUrl();
    const Pin p = bookmarkable(u) ? ws->bookmarkForUrl(spaceId(), u) : Pin{};
    m_pagePinId = p.id;
    m_addPage->setVisible(bookmarkable(u) && p.id.isEmpty());
    m_pageBox->setVisible(!p.id.isEmpty());
    if (p.id.isEmpty()) return;
    if (!m_pageTitle->hasFocus()) m_pageTitle->setText(p.title);
    m_pageFolder->clear();
    std::function<void(const QString&, int)> add = [&](const QString& parent, int depth) {
        for (const auto& f : ws->folders(spaceId()))
            if (f.parentId == parent && !f.isLive() && (depth > 0 || ws->isBookmarkRoot(f))) {
                m_pageFolder->addItem(QString(depth * 3, QChar(' ')) + f.name, f.id);
                add(f.id, depth + 1);
            }
    };
    add(QString(), 0);
    const int i = m_pageFolder->findData(p.folderId);
    if (i >= 0) m_pageFolder->setCurrentIndex(i);
}

void BookmarksPopover::fillFolder(QTreeWidgetItem* parent, const QString& folderId, const QString& sp) {
    auto* ws = Workspace::instance();
    auto* th = Theme::instance();
    for (const auto& f : ws->folders(sp)) {
        if (f.parentId != folderId || f.isLive()) continue;
        auto* it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
        it->setText(0, f.name);
        it->setIcon(0, th->glyph(Theme::Folder, 16, th->text2()));
        it->setData(0, KindRole, FolderKind);
        it->setData(0, IdRole, f.id);
        fillFolder(it, f.id, sp);
        it->setExpanded(m_open.contains(f.id));
    }
    for (const auto& p : ws->pins(sp)) {
        if (p.folderId != folderId) continue;
        auto* it = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(m_tree);
        it->setText(0, p.title.isEmpty() ? p.url : p.title);
        it->setToolTip(0, p.url);
        it->setIcon(0, FaviconCache::instance()->icon(QUrl(p.url), 16));
        it->setData(0, KindRole, BookmarkKind);
        it->setData(0, IdRole, p.id);
        it->setData(0, UrlRole, QUrl(p.url));
    }
}

void BookmarksPopover::rebuild() {
    m_inRebuild = true;
    refreshPageBox();
    m_tree->clear();
    auto* ws = Workspace::instance();
    const QString sp = spaceId();
    const QString q = m_search->text().trimmed();
    int count = 0;
    if (!q.isEmpty()) {
        // Search: a flat list, folder path in the tooltip.
        for (const Pin& p : ws->bookmarks(sp)) {
            if (!p.title.contains(q, Qt::CaseInsensitive) && !p.url.contains(q, Qt::CaseInsensitive)) continue;
            auto* it = new QTreeWidgetItem(m_tree);
            it->setText(0, p.title.isEmpty() ? p.url : p.title);
            it->setToolTip(0, ws->folder(p.folderId).name + " › " + p.url);
            it->setIcon(0, FaviconCache::instance()->icon(QUrl(p.url), 16));
            it->setData(0, KindRole, BookmarkKind);
            it->setData(0, IdRole, p.id);
            it->setData(0, UrlRole, QUrl(p.url));
            if (++count >= 200) break;
        }
        m_tree->setRootIsDecorated(false);
    } else {
        // Folders: with only the "Bookmarks" root, its contents are the top level (no extra click).
        const auto roots = ws->bookmarkRoots(sp);
        m_tree->setRootIsDecorated(true);
        if (roots.size() == 1) fillFolder(nullptr, roots.first().id, sp);
        else for (const auto& r : roots) {
            auto* it = new QTreeWidgetItem(m_tree);
            it->setText(0, r.name);
            it->setIcon(0, Theme::instance()->glyph(Theme::Folder, 16, Theme::instance()->text2()));
            it->setData(0, KindRole, FolderKind);
            it->setData(0, IdRole, r.id);
            fillFolder(it, r.id, sp);
            it->setExpanded(m_open.contains(r.id) || roots.size() <= 2);
        }
        count = int(ws->bookmarks(sp).size());
    }
    const bool none = m_tree->topLevelItemCount() == 0;
    m_tree->setVisible(!none);
    m_empty->setVisible(none);
    m_empty->setText(q.isEmpty() ? tr("No bookmarks yet. Use the star in the address bar, or import them in Settings › Import.")
                                 : tr("No bookmarks match \"%1\".").arg(q));
    m_inRebuild = false;
    if (isVisible()) adjustSize();
}

int BookmarksPopover::visibleBookmarkCount() const {
    int n = 0;
    std::function<void(QTreeWidgetItem*)> walk = [&](QTreeWidgetItem* it) {
        if (it->data(0, KindRole).toInt() == BookmarkKind) ++n;
        for (int i = 0; i < it->childCount(); ++i) walk(it->child(i));
    };
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) walk(m_tree->topLevelItem(i));
    return n;
}

void BookmarksPopover::showMenu(QTreeWidgetItem* it, const QPoint& global) {
    auto* ws = Workspace::instance();
    const QString sp = spaceId();
    QMenu m(this);
    const int kind = it ? it->data(0, KindRole).toInt() : 0;
    const QString id = it ? it->data(0, IdRole).toString() : QString();
    if (kind == BookmarkKind) {
        const QUrl u = it->data(0, UrlRole).toUrl();
        m.addAction(tr("Open"), this, [this, u] { hide(); if (openUrl) openUrl(u, false); });
        m.addAction(tr("Open in new tab"), this, [this, u] { hide(); if (openUrl) openUrl(u, true); });
        m.addSeparator();
        m.addAction(tr("Rename…"), this, [this, id, ws] {
            Pin p = ws->pin(id);
            hide();
            bool ok = false;
            const QString n = CustomModalDialog::getText(parentWidget(), tr("Rename bookmark"), tr("Name"), p.title, &ok, tr("Rename"));
            if (ok && !n.trimmed().isEmpty()) { p.title = n.trimmed(); ws->updatePin(p); emit bookmarksChanged(); }
            reopen();
        });
        QMenu* move = m.addMenu(tr("Move to"));
        std::function<void(const QString&, int)> add = [&](const QString& parent, int depth) {
            for (const auto& f : ws->folders(sp))
                if (f.parentId == parent && !f.isLive() && (depth > 0 || ws->isBookmarkRoot(f))) {
                    auto* a = move->addAction(QString(depth * 3, QChar(' ')) + f.name, this, [this, id, fid = f.id, ws] {
                        Pin p = ws->pin(id);
                        if (p.id.isEmpty() || p.folderId == fid) return;
                        p.folderId = fid;
                        ws->updatePin(p);
                        m_open.insert(fid);
                        emit bookmarksChanged();
                        rebuild();
                    });
                    a->setEnabled(f.id != ws->pin(id).folderId);
                    add(f.id, depth + 1);
                }
        };
        add(QString(), 0);
        m.addSeparator();
        m.addAction(Theme::instance()->glyph(Theme::Trash, 14, Theme::instance()->text2()), tr("Delete"), this, [this, id, ws] {
            ws->removePin(id);
            emit bookmarksChanged();
            rebuild();
        });
    } else if (kind == FolderKind) {
        m.addAction(tr("New folder inside…"), this, [this, id, ws, sp] {
            hide();
            bool ok = false;
            const QString n = CustomModalDialog::getText(parentWidget(), tr("New folder"), tr("Folder name"), tr("New folder"), &ok, tr("Create"));
            if (ok && !n.trimmed().isEmpty()) { ws->addFolder(sp, n.trimmed(), id); m_open.insert(id); emit bookmarksChanged(); }
            reopen();
        });
        m.addAction(tr("Rename…"), this, [this, id, ws] {
            PinFolder f = ws->folder(id);
            hide();
            bool ok = false;
            const QString n = CustomModalDialog::getText(parentWidget(), tr("Rename folder"), tr("Name"), f.name, &ok, tr("Rename"));
            if (ok && !n.trimmed().isEmpty()) { f.name = n.trimmed(); ws->updateFolder(f); emit bookmarksChanged(); }
            reopen();
        });
        const bool isRoot = ws->isBookmarkRoot(ws->folder(id));
        auto* del = m.addAction(Theme::instance()->glyph(Theme::Trash, 14, Theme::instance()->text2()), tr("Delete folder"), this, [this, id, ws, it] {
            const bool hasContent = it->childCount() > 0;
            if (hasContent) {
                hide();
                const bool yes = CustomModalDialog::question(parentWidget(), tr("Delete folder?"),
                    tr("\"%1\" and everything in it will be deleted.").arg(ws->folder(id).name), tr("Delete"), true);
                if (yes) { ws->removeFolder(id); emit bookmarksChanged(); }
                reopen();
                return;
            }
            ws->removeFolder(id);
            emit bookmarksChanged();
            rebuild();
        });
        // The default "Bookmarks" root holds the star's bookmarks: it can be renamed, not deleted.
        del->setEnabled(!(isRoot && id == Database::setting("bookmarks.default." + sp).toString()));
    } else {
        m.addAction(tr("New folder…"), this, [this, ws, sp] {
            hide();
            bool ok = false;
            const QString n = CustomModalDialog::getText(parentWidget(), tr("New folder"), tr("Folder name"), tr("New folder"), &ok, tr("Create"));
            if (ok && !n.trimmed().isEmpty()) { ws->addFolder(sp, n.trimmed(), ws->ensureBookmarksRoot(sp).id); emit bookmarksChanged(); }
            reopen();
        });
    }
    m.exec(global);
}

void BookmarksPopover::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Down && m_search->hasFocus() && m_tree->topLevelItemCount()) {
        m_tree->setFocus();
        m_tree->setCurrentItem(m_tree->topLevelItem(0));
        return;
    }
    FloatCard::keyPressEvent(e);
}

} // namespace sb
