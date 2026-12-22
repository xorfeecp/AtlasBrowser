#include "ui/redesign/LibraryWindow.h"
#include <functional>
#include <QHash>
#include <QSet>
#include "features/FaviconCache.h"
#include "model/Workspace.h"
#include "app/Edition.h"
#include "core/WebView.h"
#include "storage/Database.h"
#include "ui/Modal.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include "ui/design/Components.h"
#include <QButtonGroup>
#include <QClipboard>
#include <QGuiApplication>
#include <QComboBox>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace sb {

namespace {
enum Roles { UrlRole = Qt::UserRole + 1, IdRole, PathRole, StateRole, ExtraRole };

QLineEdit* searchBox(const QString& placeholder, QWidget* parent) {
    auto* e = new QLineEdit(parent);
    e->setObjectName("Search");
    e->setPlaceholderText(placeholder);
    e->setClearButtonEnabled(true);
    e->addAction(Theme::instance()->glyph(Theme::Search, 14, Theme::instance()->muted()), QLineEdit::LeadingPosition);
    return e;
}

QListWidget* list(QWidget* parent) {
    auto* l = new QListWidget(parent);
    l->setObjectName("RdList");
    l->setFrameShape(QFrame::NoFrame);
    l->setUniformItemSizes(false);
    l->setSelectionMode(QAbstractItemView::ExtendedSelection);
    l->setContextMenuPolicy(Qt::CustomContextMenu);
    l->setWordWrap(false);
    return l;
}

QString when(qint64 ms) {
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate d = t.date(), today = QDate::currentDate();
    if (d == today) return t.toString("HH:mm");
    if (d == today.addDays(-1)) return QObject::tr("Yesterday");
    return QLocale().toString(d, QLocale::ShortFormat);
}

QString kindOf(const QString& name) {
    const QString s = QFileInfo(name).suffix().toLower();
    static const QStringList docs{"pdf", "doc", "docx", "txt", "md", "rtf", "odt", "xls", "xlsx", "csv", "ppt", "pptx", "epub"};
    static const QStringList imgs{"png", "jpg", "jpeg", "gif", "webp", "svg", "bmp", "heic", "avif"};
    static const QStringList vids{"mp4", "mkv", "webm", "mov", "avi"};
    static const QStringList auds{"mp3", "wav", "flac", "m4a", "ogg", "aac"};
    static const QStringList arcs{"zip", "rar", "7z", "tar", "gz", "xz"};
    static const QStringList apps{"exe", "msi", "msix", "appx", "bat", "cmd"};
    if (docs.contains(s)) return "doc";
    if (imgs.contains(s)) return "img";
    if (vids.contains(s)) return "vid";
    if (auds.contains(s)) return "aud";
    if (arcs.contains(s)) return "arc";
    if (apps.contains(s)) return "app";
    return "other";
}

QString human(qint64 b) {
    if (b <= 0) return {};
    return QLocale().formattedDataSize(b, 1, QLocale::DataSizeTraditionalFormat);
}
} // namespace

LibraryWindow::LibraryWindow(QWidget* parent)
    : QDialog(parent, Qt::Window | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Library"));
    auto* th = Theme::instance();
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(20, 20, 20, 28);
    auto* card = new QWidget(this);
    outer->addWidget(card);
    FloatCard::paintCardBehind(this, card, th->metrics().radiusXl);
    auto* root = new QHBoxLayout(card);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // left navigation
    auto* rail = new QWidget(card);
    rail->setFixedWidth(196);
    auto* rl = new QVBoxLayout(rail);
    rl->setContentsMargins(12, 16, 12, 12);
    rl->setSpacing(2);
    auto* title = ui::heading(tr("Library"), 3, rail);
    rl->addWidget(title);
    rl->addSpacing(10);
    m_nav = new QButtonGroup(this);
    m_stack = new QStackedWidget(card);
    auto* em = EditionManager::instance();
    struct P { QString key, name; Theme::Glyph g; std::function<QWidget*()> make; bool on; };
    const QList<P> pages{
        {"bookmarks", tr("Bookmarks"), Theme::Star, [this] { return bookmarksPage(); }, true},
        {"history", tr("History"), Theme::Clock, [this] { return historyPage(); }, true},
        {"downloads", tr("Downloads"), Theme::Download, [this] { return downloadsPage(); }, true},
        {"notes", tr("Notes"), Theme::Note, [this] { return notesPage(); }, true},
        {"sessions", tr("Saved sessions"), Theme::Layers, [this] { return sessionsPage(); }, true},
        {"collections", tr("Collections"), Theme::Collection, [this] { return collectionsPage(); }, em->allows(Feature::BookmarkCollections)},
    };
    for (const P& p : pages) {
        if (!p.on) continue;
        auto* b = new QPushButton("  " + p.name, rail);
        b->setObjectName("NavItem");
        b->setIcon(th->glyph(p.g, 16, th->text2()));
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        m_nav->addButton(b, m_keys.size());
        m_keys << p.key;
        rl->addWidget(b);
        m_stack->addWidget(p.make());
    }
    rl->addStretch(1);
    connect(m_nav, &QButtonGroup::idClicked, m_stack, &QStackedWidget::setCurrentIndex);
    root->addWidget(rail);

    auto* right = new QVBoxLayout;
    right->setContentsMargins(0, 8, 8, 0);
    auto* bar = new QHBoxLayout;
    bar->addStretch(1);
    auto* close = new QToolButton(card);
    close->setObjectName("Chrome");
    close->setIcon(th->glyph(Theme::Close, 14, th->text2()));
    close->setFixedSize(30, 30);
    close->setToolTip(tr("Close (Esc)"));
    connect(close, &QToolButton::clicked, this, &QDialog::close);
    bar->addWidget(close);
    right->addLayout(bar);
    right->addWidget(m_stack, 1);
    root->addLayout(right, 1);
    resize(980, 660);
    showPage("bookmarks");

    auto* tick = new QTimer(this);          // live download progress
    tick->setInterval(1000);
    connect(tick, &QTimer::timeout, this, [this] { if (m_stack->currentWidget() && m_keys.value(m_stack->currentIndex()) == "downloads") refreshDownloads(); });
    tick->start();
}

void LibraryWindow::showPage(const QString& page) {
    const int i = std::max(0, int(m_keys.indexOf(page)));
    if (auto* b = m_nav->button(i)) b->setChecked(true);
    m_stack->setCurrentIndex(i);
}

void LibraryWindow::paintEvent(QPaintEvent*) {}
void LibraryWindow::mousePressEvent(QMouseEvent* e) { m_drag = e->globalPosition().toPoint() - frameGeometry().topLeft(); }
void LibraryWindow::mouseMoveEvent(QMouseEvent* e) { if (e->buttons() & Qt::LeftButton) move(e->globalPosition().toPoint() - m_drag); }

static QWidget* pageFrame(QWidget* parent, const QString& title, QVBoxLayout** out) {
    auto* w = new QWidget(parent);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(20, 0, 20, 16);
    l->setSpacing(10);
    l->addWidget(ui::heading(title, 2, w));
    *out = l;
    return w;
}

// ------------------------------------------------------------------ bookmarks
// The one bookmark store (pins inside bookmark roots, every Space): the same items as the star, the bookmarks popover,
// the sidebar and Ctrl+K. Favourites and tags live in pin_meta.
namespace {
QString folderPath(const QString& folderId) {
    auto* ws = Workspace::instance();
    QStringList parts;
    QString id = folderId;
    for (int guard = 0; !id.isEmpty() && guard < 32; ++guard) {
        const PinFolder f = ws->folder(id);
        if (f.id.isEmpty()) break;
        parts.prepend(f.name);
        id = f.parentId;
    }
    return parts.join(" › ");
}
} // namespace

QWidget* LibraryWindow::bookmarksPage() {
    QVBoxLayout* l;
    auto* w = pageFrame(this, tr("Bookmarks"), &l);
    auto* em = EditionManager::instance();
    auto* row = new QHBoxLayout;
    m_bmSearch = searchBox(em->allows(Feature::BookmarkCollections) ? tr("Search titles, addresses and #tags") : tr("Search bookmarks"), w);
    row->addWidget(m_bmSearch, 1);
    m_bmView = new QComboBox(w);
    m_bmView->addItems({tr("All"), tr("Favourites"), tr("Recently added")});
    if (em->allows(Feature::BookmarkAdvanced)) m_bmView->addItems({tr("Imported"), tr("Added this month"), tr("Not in a folder")});
    row->addWidget(m_bmView);
    m_bmFolder = new QComboBox(w);
    m_bmFolder->addItem(tr("All folders"), QString());
    auto* ws = Workspace::instance();
    for (const auto& sp : ws->spaces()) {
        std::function<void(const QString&, int)> add = [&](const QString& parent, int depth) {
            for (const auto& f : ws->folders(sp.id))
                if (f.parentId == parent && !f.isLive() && (depth > 0 || ws->isBookmarkRoot(f))) {
                    m_bmFolder->addItem(QString(depth * 3, QChar(' ')) + f.name + (depth == 0 && ws->spaces().size() > 1 ? "  ·  " + sp.name : QString()), f.id);
                    add(f.id, depth + 1);
                }
        };
        add(QString(), 0);
    }
    row->addWidget(m_bmFolder);
    l->addLayout(row);
    m_bmList = list(w);
    l->addWidget(m_bmList, 1);
    l->addWidget(ui::caption(tr("Double-click to open · right-click for favourite, tags and more · the star in the address bar adds the page you're on"), w));
    connect(m_bmSearch, &QLineEdit::textChanged, this, &LibraryWindow::loadBookmarks);
    connect(m_bmView, &QComboBox::currentIndexChanged, this, &LibraryWindow::loadBookmarks);
    connect(m_bmFolder, &QComboBox::currentIndexChanged, this, &LibraryWindow::loadBookmarks);
    connect(ws, &Workspace::pinsChanged, this, [this] { if (m_bmList && m_bmList->isVisible()) loadBookmarks(); });
    connect(m_bmList, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { emit openUrl(it->data(UrlRole).toUrl(), false); });
    connect(m_bmList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& p) {
        auto* it = m_bmList->itemAt(p);
        if (!it || it->data(IdRole).toString().isEmpty()) return;
        const QString id = it->data(IdRole).toString();
        auto* em = EditionManager::instance();
        QMenu m(this);
        m.addAction(tr("Open in new tab"), this, [this, it] { emit openUrl(it->data(UrlRole).toUrl(), true); });
        const bool fav = it->data(StateRole).toBool();
        m.addAction(fav ? tr("Remove from favourites") : tr("Add to favourites"), this, [this, id, fav] {
            Database::exec("INSERT INTO pin_meta(pin_id,favorite) VALUES(?,?) ON CONFLICT(pin_id) DO UPDATE SET favorite=excluded.favorite", {id, fav ? 0 : 1});
            loadBookmarks();
        });
        m.addAction(tr("Rename…"), this, [this, id] {
            Pin pin = Workspace::instance()->pin(id);
            bool ok = false;
            const QString n = CustomModalDialog::getText(this, tr("Rename bookmark"), tr("Name"), pin.title, &ok, tr("Rename"));
            if (!ok || n.trimmed().isEmpty()) return;
            pin.title = n.trimmed();
            Workspace::instance()->updatePin(pin);
        });
        if (em->allows(Feature::BookmarkCollections)) {
            m.addAction(tr("Edit tags…"), this, [this, id, it] {
                bool ok = false;
                const QString tags = CustomModalDialog::getText(this, tr("Tags"), tr("Separate tags with spaces, for example: study physics"),
                                                                it->data(ExtraRole).toString(), &ok, tr("Save"));
                if (!ok) return;
                Database::exec("INSERT INTO pin_meta(pin_id,tags) VALUES(?,?) ON CONFLICT(pin_id) DO UPDATE SET tags=excluded.tags",
                               {id, tags.simplified().toLower()});
                loadBookmarks();
            });
            auto* sub = m.addMenu(tr("Add to collection"));
            auto c = Database::exec("SELECT id,name FROM collections ORDER BY position, name");
            while (c.next()) {
                const QString cid = c.value(0).toString();
                sub->addAction(c.value(1).toString(), this, [it, cid] {
                    Database::exec("INSERT INTO collection_items(collection_id,title,url,added) VALUES(?,?,?,?)",
                                   {cid, it->text().section('\n', 0, 0), it->data(UrlRole).toUrl().toString(), QDateTime::currentMSecsSinceEpoch()});
                });
            }
            if (sub->isEmpty()) sub->addAction(tr("No collections yet"))->setEnabled(false);
        }
        m.addSeparator();
        m.addAction(tr("Delete"), this, [this] {
            const auto sel = m_bmList->selectedItems();
            if (sel.size() > 1 && !CustomModalDialog::question(this, tr("Delete bookmarks"), tr("Delete %n bookmark(s)?", "", int(sel.size())), tr("Delete"), true)) return;
            QStringList ids;
            for (auto* s : sel) ids << s->data(IdRole).toString();
            for (const QString& pid : ids) if (!pid.isEmpty()) Workspace::instance()->removePin(pid);
            loadBookmarks();
        });
        m.exec(m_bmList->viewport()->mapToGlobal(p));
    });
    loadBookmarks();
    return w;
}

void LibraryWindow::loadBookmarks() {
    if (!m_bmList) return;
    m_bmList->clear();
    auto* ws = Workspace::instance();
    struct Meta { bool fav = false; QString tags; qint64 added = 0; qint64 rowid = 0; };
    QHash<QString, Meta> meta;
    {
        auto q = Database::exec("SELECT p.id, p.rowid, COALESCE(m.favorite,0), COALESCE(m.tags,''), COALESCE(m.added,0)"
                                " FROM pins p LEFT JOIN pin_meta m ON m.pin_id=p.id");
        while (q.next()) meta.insert(q.value(0).toString(), {q.value(2).toBool(), q.value(3).toString(), q.value(4).toLongLong(), q.value(1).toLongLong()});
    }
    QString text = m_bmSearch->text().trimmed();
    QStringList wantTags;
    for (const QString& word : text.split(' ', Qt::SkipEmptyParts))
        if (word.startsWith('#') && word.size() > 1) { wantTags << word.mid(1).toLower(); text.remove(word); }
    text = text.simplified();
    const QString folderFilter = m_bmFolder->currentData().toString();
    QSet<QString> inFolder;
    if (!folderFilter.isEmpty()) {
        QStringList stack{folderFilter};
        while (!stack.isEmpty()) {
            const QString id = stack.takeLast();
            inFolder.insert(id);
            for (const auto& f : ws->folders(ws->folder(folderFilter).spaceId)) if (f.parentId == id) stack << f.id;
        }
    }
    const qint64 monthAgo = QDateTime::currentDateTime().addDays(-30).toMSecsSinceEpoch();
    QSet<QString> defaultRoots;                  // the star's "Bookmarks" folder in each Space; anything else was imported
    for (const auto& sp : ws->spaces()) defaultRoots.insert(Database::setting("bookmarks.default." + sp.id).toString());
    struct Row { Pin p; Meta m; };
    QList<Row> rows;
    for (const auto& sp : ws->spaces())
        for (const Pin& p : ws->bookmarks(sp.id)) {
            const Meta m = meta.value(p.id);
            if (!text.isEmpty() && !p.title.contains(text, Qt::CaseInsensitive) && !p.url.contains(text, Qt::CaseInsensitive)) continue;
            bool tagsOk = true;
            for (const QString& t : wantTags) tagsOk &= (" " + m.tags + " ").contains(" " + t + " ");
            if (!tagsOk) continue;
            if (!folderFilter.isEmpty() && !inFolder.contains(p.folderId)) continue;
            const PinFolder f = ws->folder(p.folderId);
            const bool atRoot = ws->isBookmarkRoot(f);
            const bool imported = !defaultRoots.contains([&] {
                QString id = p.folderId;          // the root this bookmark lives under
                for (int g = 0; g < 32; ++g) { const PinFolder x = ws->folder(id); if (x.parentId.isEmpty()) return x.id; id = x.parentId; }
                return id;
            }());
            switch (m_bmView->currentIndex()) {
            case 1: if (!m.fav) continue; break;
            case 3: if (!imported) continue; break;
            case 4: if (m.added < monthAgo) continue; break;
            case 5: if (!atRoot) continue; break;
            default: break;
            }
            rows.push_back({p, m});
        }
    if (m_bmView->currentIndex() == 2)          // Recently added: newest first (insertion order), 200 at most
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.m.rowid > b.m.rowid; });
    else
        std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
            if (a.m.fav != b.m.fav) return a.m.fav;
            return a.p.title.compare(b.p.title, Qt::CaseInsensitive) < 0;
        });
    const int cap = m_bmView->currentIndex() == 2 ? 200 : 2000;
    auto* th = Theme::instance();
    for (int i = 0; i < rows.size() && i < cap; ++i) {
        const Pin& p = rows[i].p;
        const Meta& m = rows[i].m;
        QString second = QUrl(p.url).host();
        const QString path = folderPath(p.folderId);
        if (!path.isEmpty()) second += "  ·  " + path;
        if (!m.tags.isEmpty()) second += "  ·  #" + m.tags.split(' ', Qt::SkipEmptyParts).join(" #");
        auto* it = new QListWidgetItem((p.title.isEmpty() ? p.url : p.title) + "\n" + second);
        it->setToolTip(p.url);
        it->setIcon(m.fav ? th->glyph(Theme::Star, 16, th->accent()) : FaviconCache::instance()->icon(QUrl(p.url), 16));
        it->setData(UrlRole, QUrl(p.url));
        it->setData(IdRole, p.id);
        it->setData(StateRole, m.fav);
        it->setData(ExtraRole, m.tags);
        m_bmList->addItem(it);
    }
    if (!m_bmList->count()) {
        const bool filtered = !text.isEmpty() || !wantTags.isEmpty() || !folderFilter.isEmpty() || m_bmView->currentIndex() != 0;
        auto* it = new QListWidgetItem(filtered ? tr("No bookmarks match.")
                                                : tr("No bookmarks yet. Use the star in the address bar to add the page you're on."));
        it->setFlags(Qt::NoItemFlags);
        m_bmList->addItem(it);
    }
}

// ------------------------------------------------------------------ history
QWidget* LibraryWindow::historyPage() {
    QVBoxLayout* l;
    auto* w = pageFrame(this, tr("History"), &l);
    auto* row = new QHBoxLayout;
    m_hSearch = searchBox(tr("Search history"), w);
    row->addWidget(m_hSearch, 1);
    m_hRange = new QComboBox(w);
    m_hRange->addItems({tr("Any time"), tr("Today"), tr("Last 7 days"), tr("Last 30 days")});
    row->addWidget(m_hRange);
    l->addLayout(row);
    m_hList = list(w);
    l->addWidget(m_hList, 1);
    auto* foot = new QHBoxLayout;
    foot->addWidget(ui::caption(tr("Double-click to open · Delete removes the selected entries"), w), 1);
    auto* clearDay = ui::ghost(tr("Clear today"), w);
    connect(clearDay, &QPushButton::clicked, this, [this] {
        if (!CustomModalDialog::question(this, tr("Clear today's history"), tr("Delete everything you visited today?"), tr("Delete"), true)) return;
        Database::exec("DELETE FROM history WHERE last_visit>=?", {QDateTime(QDate::currentDate(), QTime(0, 0)).toMSecsSinceEpoch()});
        loadHistory();
    });
    foot->addWidget(clearDay);
    l->addLayout(foot);
    connect(m_hSearch, &QLineEdit::textChanged, this, &LibraryWindow::loadHistory);
    connect(m_hRange, &QComboBox::currentIndexChanged, this, &LibraryWindow::loadHistory);
    connect(m_hList, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { if (it->data(UrlRole).isValid()) emit openUrl(it->data(UrlRole).toUrl(), false); });
    connect(m_hList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& p) {
        if (!m_hList->itemAt(p) || !m_hList->itemAt(p)->data(UrlRole).isValid()) return;
        QMenu m(this);
        m.addAction(tr("Open in new tab"), this, [this, p] { emit openUrl(m_hList->itemAt(p)->data(UrlRole).toUrl(), true); });
        m.addAction(tr("Delete from history"), this, [this] {
            for (auto* s : m_hList->selectedItems()) Database::exec("DELETE FROM history WHERE url=?", {s->data(UrlRole).toUrl().toString()});
            loadHistory();
        });
        m.exec(m_hList->viewport()->mapToGlobal(p));
    });
    loadHistory();
    return w;
}

void LibraryWindow::loadHistory() {
    if (!m_hList) return;
    m_hList->clear();
    QString sql = "SELECT url,title,last_visit,visit_count FROM history WHERE 1=1";
    QVariantList args;
    if (const QString t = m_hSearch->text().trimmed(); !t.isEmpty()) { sql += " AND (title LIKE ? OR url LIKE ?)"; args << "%" + t + "%" << "%" + t + "%"; }
    const int r = m_hRange->currentIndex();
    if (r > 0) {
        const QDateTime from = r == 1 ? QDateTime(QDate::currentDate(), QTime(0, 0)) : QDateTime::currentDateTime().addDays(r == 2 ? -7 : -30);
        sql += " AND last_visit>=?";
        args << from.toMSecsSinceEpoch();
    }
    sql += " ORDER BY last_visit DESC LIMIT 1500";
    auto q = Database::exec(sql, args);
    auto* th = Theme::instance();
    QDate lastDay;
    while (q.next()) {
        const QDateTime t = QDateTime::fromMSecsSinceEpoch(q.value(2).toLongLong());
        if (t.date() != lastDay) {             // day headers
            lastDay = t.date();
            auto* h = new QListWidgetItem(lastDay == QDate::currentDate() ? tr("Today") : lastDay == QDate::currentDate().addDays(-1) ? tr("Yesterday")
                                                                                       : QLocale().toString(lastDay, QLocale::LongFormat));
            h->setFlags(Qt::NoItemFlags);
            h->setFont(th->uiFont(12, QFont::DemiBold));
            m_hList->addItem(h);
        }
        const QString title = q.value(1).toString().isEmpty() ? q.value(0).toString() : q.value(1).toString();
        auto* it = new QListWidgetItem(title + "\n" + t.toString("HH:mm") + "  ·  " + QUrl(q.value(0).toString()).host());
        it->setToolTip(q.value(0).toString());
        it->setIcon(th->glyph(Theme::Globe, 16, th->muted()));
        it->setData(UrlRole, QUrl(q.value(0).toString()));
        m_hList->addItem(it);
    }
}

// ------------------------------------------------------------------ downloads
QWidget* LibraryWindow::downloadsPage() {
    QVBoxLayout* l;
    auto* w = pageFrame(this, tr("Downloads"), &l);
    auto* em = EditionManager::instance();
    auto* row = new QHBoxLayout;
    m_dSearch = searchBox(tr("Search downloads"), w);
    m_dSearch->setVisible(em->allows(Feature::DownloadOrganisation));
    row->addWidget(m_dSearch, 1);
    m_dKind = new QComboBox(w);
    m_dKind->addItem(tr("All files"), QString());
    m_dKind->addItem(tr("Documents"), "doc");
    m_dKind->addItem(tr("Images"), "img");
    m_dKind->addItem(tr("Video"), "vid");
    m_dKind->addItem(tr("Audio"), "aud");
    m_dKind->addItem(tr("Archives"), "arc");
    m_dKind->addItem(tr("Programs"), "app");
    m_dKind->setVisible(em->allows(Feature::DownloadOrganisation));
    row->addWidget(m_dKind);
    if (!em->allows(Feature::DownloadOrganisation)) row->addStretch(1);
    l->addLayout(row);
    auto* body = new QHBoxLayout;
    m_dList = list(w);
    body->addWidget(m_dList, 3);
    if (em->allows(Feature::DownloadAdvanced)) {        // Premium: image preview + details
        m_dPreview = new QLabel(w);
        m_dPreview->setObjectName("RdCardSoft");
        m_dPreview->setAlignment(Qt::AlignCenter);
        m_dPreview->setWordWrap(true);
        m_dPreview->setMinimumWidth(220);
        m_dPreview->setText(tr("Select a file to preview it"));
        body->addWidget(m_dPreview, 2);
        connect(m_dList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* it) {
            if (!it || !m_dPreview) return;
            const QString path = it->data(PathRole).toString();
            QImageReader r(path);
            if (!path.isEmpty() && r.canRead()) {
                r.setScaledSize(r.size().scaled(QSize(260, 260), Qt::KeepAspectRatio));
                m_dPreview->setPixmap(QPixmap::fromImage(r.read()));
            } else {
                const QFileInfo fi(path);
                m_dPreview->setPixmap({});
                m_dPreview->setText(fi.exists() ? QStringLiteral("%1\n%2\n%3").arg(fi.fileName(), human(fi.size()), QLocale().toString(fi.lastModified(), QLocale::ShortFormat))
                                                : tr("The file is no longer in this folder."));
            }
        });
    }
    l->addLayout(body, 1);
    auto* foot = new QHBoxLayout;
    foot->addWidget(ui::caption(tr("Double-click opens the file · right-click to pause, resume, cancel or show it in its folder"), w), 1);
    auto* folder = ui::ghost(tr("Open folder"), w);
    connect(folder, &QPushButton::clicked, this, [] {
        QString d = Database::setting("downloads.folder").toString();
        if (d.isEmpty()) d = QDir::homePath() + "/Downloads";
        QDesktopServices::openUrl(QUrl::fromLocalFile(d));
    });
    foot->addWidget(folder);
    if (em->allows(Feature::DownloadOrganisation)) {
        auto* clear = ui::ghost(tr("Clear list"), w);
        connect(clear, &QPushButton::clicked, this, [this] {
            if (!CustomModalDialog::question(this, tr("Clear download list"), tr("Remove finished downloads from this list? The files stay where they are."), tr("Clear")))
                return;
            Database::exec("DELETE FROM download_history WHERE state<>'in_progress' AND state<>'paused'");
            refreshDownloads();
        });
        foot->addWidget(clear);
    }
    l->addLayout(foot);
    connect(m_dSearch, &QLineEdit::textChanged, this, &LibraryWindow::refreshDownloads);
    connect(m_dKind, &QComboBox::currentIndexChanged, this, &LibraryWindow::refreshDownloads);
    connect(m_dList, &QListWidget::itemActivated, this, [](QListWidgetItem* it) {
        const QString p = it->data(PathRole).toString();
        if (!p.isEmpty() && QFileInfo::exists(p)) QDesktopServices::openUrl(QUrl::fromLocalFile(p));
    });
    connect(m_dList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& p) {
        if (auto* it = m_dList->itemAt(p)) downloadMenu(it, m_dList->viewport()->mapToGlobal(p));
    });
    refreshDownloads();
    return w;
}

void LibraryWindow::refreshDownloads() {
    if (!m_dList) return;
    const QString keep = m_dList->currentItem() ? m_dList->currentItem()->data(IdRole).toString() : QString();
    m_dList->clear();
    QString sql = "SELECT id,name,path,url,bytes,state,started,finished FROM download_history WHERE 1=1";
    QVariantList args;
    if (m_dSearch->isVisible()) {
        if (const QString t = m_dSearch->text().trimmed(); !t.isEmpty()) { sql += " AND (name LIKE ? OR url LIKE ?)"; args << "%" + t + "%" << "%" + t + "%"; }
    }
    // Minimal keeps a short list (the files are in the Downloads folder); Balanced and Premium keep the history.
    sql += EditionManager::instance()->allows(Feature::DownloadOrganisation) ? " ORDER BY started DESC LIMIT 1000" : " ORDER BY started DESC LIMIT 50";
    auto q = Database::exec(sql, args);
    auto* th = Theme::instance();
    const QString kind = m_dKind->currentData().toString();
    while (q.next()) {
        const QString name = q.value(1).toString();
        if (!kind.isEmpty() && kindOf(name) != kind) continue;
        const QString state = q.value(5).toString();
        const QString path = q.value(2).toString();
        QString status;
        if (state == "in_progress") status = tr("Downloading… %1").arg(human(q.value(4).toLongLong()));
        else if (state == "paused") status = tr("Paused");
        else if (state == "failed") status = tr("Failed or cancelled");
        else status = (QFileInfo::exists(path) ? human(QFileInfo(path).size()) : tr("Moved or deleted")) + "  ·  " + when(q.value(7).toLongLong());
        auto* it = new QListWidgetItem(name + "\n" + status + "  ·  " + QUrl(q.value(3).toString()).host());
        it->setIcon(th->glyph(state == "in_progress" ? Theme::Download : state == "paused" ? Theme::Pause : state == "failed" ? Theme::Close : Theme::Check,
                              16, state == "failed" ? th->palette().danger : th->text2()));
        it->setData(IdRole, q.value(0));
        it->setData(PathRole, path);
        it->setData(StateRole, state);
        it->setData(UrlRole, QUrl(q.value(3).toString()));
        m_dList->addItem(it);
        if (q.value(0).toString() == keep) m_dList->setCurrentItem(it);
    }
    if (!m_dList->count()) {
        auto* it = new QListWidgetItem(tr("No downloads yet."));
        it->setFlags(Qt::NoItemFlags);
        m_dList->addItem(it);
    }
}

void LibraryWindow::downloadMenu(QListWidgetItem* it, const QPoint& at) {
    const QString id = it->data(IdRole).toString(), state = it->data(StateRole).toString(), path = it->data(PathRole).toString();
    if (id.isEmpty()) return;
    QMenu m(this);
    if (state == "in_progress") {
        m.addAction(tr("Pause"), this, [this, id] { WebView::pauseDownload(id); QTimer::singleShot(300, this, &LibraryWindow::refreshDownloads); });
        m.addAction(tr("Cancel"), this, [this, id] { WebView::cancelDownload(id); QTimer::singleShot(300, this, &LibraryWindow::refreshDownloads); });
    } else if (state == "paused") {
        m.addAction(tr("Resume"), this, [this, id] { WebView::resumeDownload(id); QTimer::singleShot(300, this, &LibraryWindow::refreshDownloads); });
        m.addAction(tr("Cancel"), this, [this, id] { WebView::cancelDownload(id); QTimer::singleShot(300, this, &LibraryWindow::refreshDownloads); });
    } else {
        if (QFileInfo::exists(path)) {
            m.addAction(tr("Open"), this, [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
            m.addAction(tr("Show in folder"), this, [path] { QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(path)}); });
        }
        m.addAction(tr("Copy download address"), this, [it] { QGuiApplication::clipboard()->setText(it->data(UrlRole).toUrl().toString()); });
        m.addAction(tr("Download again"), this, [this, it] { emit openUrl(it->data(UrlRole).toUrl(), true); });
        m.addSeparator();
        m.addAction(tr("Remove from list"), this, [this, id] { Database::exec("DELETE FROM download_history WHERE id=?", {id}); refreshDownloads(); });
    }
    m.exec(at);
}

// ------------------------------------------------------------------ notes
QWidget* LibraryWindow::notesPage() {
    QVBoxLayout* l;
    auto* w = pageFrame(this, tr("Notes"), &l);
    auto* body = new QHBoxLayout;
    auto* left = new QVBoxLayout;
    auto* add = ui::secondary(tr("New note"), w);
    add->setIcon(Theme::instance()->glyph(Theme::Add, 14));
    left->addWidget(add);
    m_nList = list(w);
    m_nList->setSelectionMode(QAbstractItemView::SingleSelection);
    left->addWidget(m_nList, 1);
    body->addLayout(left, 2);
    auto* right = new QVBoxLayout;
    m_nTitle = new QLineEdit(w);
    m_nTitle->setPlaceholderText(tr("Title"));
    m_nTitle->setFont(Theme::instance()->uiFont(16, QFont::DemiBold));
    m_nBody = new QPlainTextEdit(w);
    m_nBody->setPlaceholderText(tr("Write anything. Notes are saved as you type and stay on this PC."));
    right->addWidget(m_nTitle);
    right->addWidget(m_nBody, 1);
    auto* actions = new QHBoxLayout;
    auto* addPage = ui::ghost(tr("Add current page"), w);
    auto* del = ui::ghost(tr("Delete note"), w);
    actions->addWidget(addPage);
    actions->addStretch(1);
    actions->addWidget(del);
    right->addLayout(actions);
    body->addLayout(right, 3);
    l->addLayout(body, 1);

    auto save = [this] {
        if (m_loadingNote) return;
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (m_noteId.isEmpty()) {
            if (m_nTitle->text().trimmed().isEmpty() && m_nBody->toPlainText().trimmed().isEmpty()) return;
            m_noteId = Database::newId();
            Database::exec("INSERT INTO notes(id,title,body,url,created,updated) VALUES(?,?,?,?,?,?)",
                           {m_noteId, m_nTitle->text(), m_nBody->toPlainText(), QString(), now, now});
        } else {
            Database::exec("UPDATE notes SET title=?,body=?,updated=? WHERE id=?", {m_nTitle->text(), m_nBody->toPlainText(), now, m_noteId});
        }
        if (auto* it = m_nList->currentItem(); it && it->data(IdRole).toString() == m_noteId)
            it->setText(m_nTitle->text().isEmpty() ? tr("Untitled note") : m_nTitle->text());
        else loadNotes();
    };
    auto* debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(400);
    connect(debounce, &QTimer::timeout, this, save);
    connect(m_nTitle, &QLineEdit::textChanged, debounce, qOverload<>(&QTimer::start));
    connect(m_nBody, &QPlainTextEdit::textChanged, debounce, qOverload<>(&QTimer::start));
    connect(add, &QPushButton::clicked, this, [this, debounce] {
        if (debounce->isActive()) { debounce->stop(); }
        m_loadingNote = true;
        m_noteId.clear();
        m_nList->clearSelection();
        m_nTitle->clear();
        m_nBody->clear();
        m_loadingNote = false;
        m_nTitle->setFocus();
    });
    connect(m_nList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* it) {
        if (!it) return;
        auto q = Database::exec("SELECT title,body FROM notes WHERE id=?", {it->data(IdRole)});
        if (!q.next()) return;
        m_loadingNote = true;
        m_noteId = it->data(IdRole).toString();
        m_nTitle->setText(q.value(0).toString());
        m_nBody->setPlainText(q.value(1).toString());
        m_loadingNote = false;
    });
    connect(addPage, &QPushButton::clicked, this, [this] {
        if (!currentPage) return;
        const auto [t, u] = currentPage();
        if (u.isEmpty()) return;
        m_nBody->appendPlainText(QStringLiteral("%1\n%2\n").arg(t, u.toString()));
    });
    connect(del, &QPushButton::clicked, this, [this] {
        if (m_noteId.isEmpty()) return;
        if (!CustomModalDialog::question(this, tr("Delete note"), tr("Delete \u201C%1\u201D?").arg(m_nTitle->text().isEmpty() ? tr("Untitled note") : m_nTitle->text()),
                                         tr("Delete"), true)) return;
        Database::exec("DELETE FROM notes WHERE id=?", {m_noteId});
        m_loadingNote = true;
        m_noteId.clear();
        m_nTitle->clear();
        m_nBody->clear();
        m_loadingNote = false;
        loadNotes();
    });
    loadNotes();
    return w;
}

void LibraryWindow::loadNotes() {
    const QString keep = m_noteId;
    QSignalBlocker b(m_nList);
    m_nList->clear();
    auto q = Database::exec("SELECT id,title,updated FROM notes ORDER BY updated DESC");
    while (q.next()) {
        auto* it = new QListWidgetItem(q.value(1).toString().isEmpty() ? tr("Untitled note") : q.value(1).toString());
        it->setData(IdRole, q.value(0));
        it->setToolTip(when(q.value(2).toLongLong()));
        m_nList->addItem(it);
        if (q.value(0).toString() == keep) m_nList->setCurrentItem(it);
    }
}

// ------------------------------------------------------------------ saved sessions
QWidget* LibraryWindow::sessionsPage() {
    QVBoxLayout* l;
    auto* w = pageFrame(this, tr("Saved sessions"), &l);
    l->addWidget(ui::body(tr("Save the tabs of the current Space under a name and bring them back later. Atlas also reopens your "
                             "last session by itself when it starts."), w, true));
    auto* save = ui::primary(tr("Save current tabs…"), w);
    l->addWidget(save, 0, Qt::AlignLeft);
    m_sList = list(w);
    m_sList->setSelectionMode(QAbstractItemView::SingleSelection);
    l->addWidget(m_sList, 1);
    l->addWidget(ui::caption(tr("Double-click to reopen a session's tabs · right-click to rename or delete"), w));
    connect(save, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString name = CustomModalDialog::getText(this, tr("Save session"), tr("Name"),
                                                        QLocale().toString(QDateTime::currentDateTime(), QLocale::ShortFormat), &ok, tr("Save"));
        if (!ok || name.trimmed().isEmpty()) return;
        emit saveSessionRequested(name.trimmed());
        QTimer::singleShot(100, this, &LibraryWindow::loadSessions);
    });
    connect(m_sList, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) {
        auto q = Database::exec("SELECT tabs_json,name FROM saved_sessions WHERE id=?", {it->data(IdRole)});
        if (q.next()) emit restoreSession(QJsonDocument::fromJson(q.value(0).toByteArray()).array(), q.value(1).toString());
    });
    connect(m_sList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& p) {
        auto* it = m_sList->itemAt(p);
        if (!it) return;
        const QString id = it->data(IdRole).toString();
        QMenu m(this);
        m.addAction(tr("Reopen"), this, [this, it] { emit m_sList->itemActivated(it); });
        m.addAction(tr("Rename…"), this, [this, id, it] {
            bool ok = false;
            const QString n = CustomModalDialog::getText(this, tr("Rename session"), tr("Name"), it->data(ExtraRole).toString(), &ok, tr("Rename"));
            if (ok && !n.trimmed().isEmpty()) { Database::exec("UPDATE saved_sessions SET name=? WHERE id=?", {n.trimmed(), id}); loadSessions(); }
        });
        m.addAction(tr("Delete"), this, [this, id] { Database::exec("DELETE FROM saved_sessions WHERE id=?", {id}); loadSessions(); });
        m.exec(m_sList->viewport()->mapToGlobal(p));
    });
    loadSessions();
    return w;
}

void LibraryWindow::loadSessions() {
    m_sList->clear();
    auto q = Database::exec("SELECT id,name,tabs_json,created FROM saved_sessions ORDER BY created DESC");
    while (q.next()) {
        const int n = int(QJsonDocument::fromJson(q.value(2).toByteArray()).array().size());
        auto* it = new QListWidgetItem(q.value(1).toString() + "\n" + tr("%n tab(s)", "", n) + "  ·  " + when(q.value(3).toLongLong()));
        it->setIcon(Theme::instance()->glyph(Theme::Layers, 16, Theme::instance()->text2()));
        it->setData(IdRole, q.value(0));
        it->setData(ExtraRole, q.value(1));
        m_sList->addItem(it);
    }
}

// ------------------------------------------------------------------ collections (Balanced, Premium)
QWidget* LibraryWindow::collectionsPage() {
    QVBoxLayout* l;
    auto* w = pageFrame(this, tr("Collections"), &l);
    l->addWidget(ui::body(tr("Gather pages for a project or a topic. Collections are separate from bookmarks, so research doesn't clutter them."), w, true));
    auto* body = new QHBoxLayout;
    auto* left = new QVBoxLayout;
    auto* add = ui::secondary(tr("New collection"), w);
    left->addWidget(add);
    m_cList = list(w);
    m_cList->setSelectionMode(QAbstractItemView::SingleSelection);
    left->addWidget(m_cList, 1);
    body->addLayout(left, 2);
    auto* right = new QVBoxLayout;
    auto* addPage = ui::secondary(tr("Add current page"), w);
    right->addWidget(addPage, 0, Qt::AlignLeft);
    m_cItems = list(w);
    right->addWidget(m_cItems, 1);
    body->addLayout(right, 3);
    l->addLayout(body, 1);
    connect(add, &QPushButton::clicked, this, [this] {
        bool ok = false;
        const QString n = CustomModalDialog::getText(this, tr("New collection"), tr("Name"), {}, &ok, tr("Create"));
        if (!ok || n.trimmed().isEmpty()) return;
        Database::exec("INSERT INTO collections(id,name,position,created) VALUES(?,?,?,?)",
                       {Database::newId(), n.trimmed(), m_cList->count(), QDateTime::currentMSecsSinceEpoch()});
        loadCollections();
    });
    connect(m_cList, &QListWidget::currentItemChanged, this, &LibraryWindow::loadCollectionItems);
    connect(m_cList, &QListWidget::customContextMenuRequested, this, [this](const QPoint& p) {
        auto* it = m_cList->itemAt(p);
        if (!it) return;
        const QString id = it->data(IdRole).toString();
        QMenu m(this);
        m.addAction(tr("Open all"), this, [this, id] {
            auto q = Database::exec("SELECT url FROM collection_items WHERE collection_id=? ORDER BY id", {id});
            while (q.next()) emit openUrl(QUrl(q.value(0).toString()), true);
        });
        m.addAction(tr("Delete collection"), this, [this, id, it] {
            if (!CustomModalDialog::question(this, tr("Delete collection"), tr("Delete \u201C%1\u201D and its saved pages?").arg(it->text()), tr("Delete"), true)) return;
            Database::exec("DELETE FROM collection_items WHERE collection_id=?", {id});
            Database::exec("DELETE FROM collections WHERE id=?", {id});
            loadCollections();
        });
        m.exec(m_cList->viewport()->mapToGlobal(p));
    });
    connect(addPage, &QPushButton::clicked, this, [this] {
        auto* c = m_cList->currentItem();
        if (!c || !currentPage) return;
        const auto [t, u] = currentPage();
        if (u.isEmpty()) return;
        Database::exec("INSERT INTO collection_items(collection_id,title,url,added) VALUES(?,?,?,?)",
                       {c->data(IdRole), t, u.toString(), QDateTime::currentMSecsSinceEpoch()});
        loadCollectionItems();
    });
    connect(m_cItems, &QListWidget::itemActivated, this, [this](QListWidgetItem* it) { emit openUrl(it->data(UrlRole).toUrl(), false); });
    connect(m_cItems, &QListWidget::customContextMenuRequested, this, [this](const QPoint& p) {
        auto* it = m_cItems->itemAt(p);
        if (!it) return;
        QMenu m(this);
        m.addAction(tr("Remove from collection"), this, [this, it] { Database::exec("DELETE FROM collection_items WHERE id=?", {it->data(IdRole)}); loadCollectionItems(); });
        m.exec(m_cItems->viewport()->mapToGlobal(p));
    });
    loadCollections();
    return w;
}

void LibraryWindow::loadCollections() {
    QSignalBlocker b(m_cList);
    m_cList->clear();
    auto q = Database::exec("SELECT c.id,c.name,(SELECT COUNT(*) FROM collection_items i WHERE i.collection_id=c.id) FROM collections c ORDER BY position, name");
    while (q.next()) {
        auto* it = new QListWidgetItem(q.value(1).toString());
        it->setData(IdRole, q.value(0));
        it->setToolTip(tr("%n page(s)", "", q.value(2).toInt()));
        it->setIcon(Theme::instance()->glyph(Theme::Collection, 16, Theme::instance()->accent()));
        m_cList->addItem(it);
    }
    if (m_cList->count()) m_cList->setCurrentRow(0);
    loadCollectionItems();
}

void LibraryWindow::loadCollectionItems() {
    m_cItems->clear();
    auto* c = m_cList->currentItem();
    if (!c) return;
    auto q = Database::exec("SELECT id,title,url FROM collection_items WHERE collection_id=? ORDER BY id DESC", {c->data(IdRole)});
    while (q.next()) {
        auto* it = new QListWidgetItem((q.value(1).toString().isEmpty() ? q.value(2).toString() : q.value(1).toString()) + "\n" + QUrl(q.value(2).toString()).host());
        it->setData(IdRole, q.value(0));
        it->setData(UrlRole, QUrl(q.value(2).toString()));
        it->setIcon(Theme::instance()->glyph(Theme::Globe, 16, Theme::instance()->muted()));
        m_cItems->addItem(it);
    }
}

} // namespace sb
