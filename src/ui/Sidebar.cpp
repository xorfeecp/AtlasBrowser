#include "ui/Sidebar.h"
#include <tuple>
#include <QRegularExpression>
#include "ui/BrowserTab.h"
#include "ui/Theme.h"
#include "ui/redesign/SpaceSwitcher.h"
#include "model/Workspace.h"
#include "features/FaviconCache.h"
#include "ui/AccountBar.h"
#include "ui/TabPreview.h"
#include "ui/FavoritesGrid.h"
#include "ui/Controls.h"
#include "ui/Modal.h"
#include "storage/Database.h"
#include <algorithm>
#include <QApplication>
#include <QDrag>
#include <QGridLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QSet>
#include <QUrl>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QKeyEvent>
#include <QToolTip>
#include <QHelpEvent>
#include <memory>
#include "ui/AtlasLogo.h"

namespace sb {

static const char* kTabMime = "application/x-sb-tab";
static const char* kPinMime = "application/x-sb-pin";

// ----------------------------------------------------------------- delegate
class SidebarDelegate : public QStyledItemDelegate {
public:
    SidebarDelegate(SidebarTree* tree) : QStyledItemDelegate(tree), m_tree(tree) {}
    QPersistentModelIndex hovered;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex& idx) const override {
        const int kind = idx.data(RoleKind).toInt();
        if (kind == KindSection) return {10, m_tree->compact() ? 10 : 28};
        if (kind == KindFeedItem) return {10, m_tree->compact() ? 0 : 26};
        return {10, 36};
    }

    static QRect closeRect(const QRect& row) { return QRect(row.right() - 28, row.top() + 7, 20, row.height() - 14); }
    // Speaker of a tab playing audio (the row is hovered when it is clicked, so it sits left of the close button).
    static QRect speakerRect(const QRect& row) {
        const QRect r = row.adjusted(2, 1, -2, -1);
        return QRect(closeRect(row).left() - 2 - 20, r.center().y() - 9, 20, 18);
    }
    static QRect compactSpeakerRect(const QRect& row, int viewportWidth) {
        const QRect sq((viewportWidth - 36) / 2, row.top() + (row.height() - 32) / 2, 36, 32);
        return QRect(sq.right() - 13, sq.bottom() - 13, 16, 16);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        auto* th = Theme::instance();
        const int kind = idx.data(RoleKind).toInt();
        const bool compact = m_tree->compact();
        QRect r = opt.rect.adjusted(2, 1, -2, -1);   // 34px row card
        p->save();
        p->setRenderHint(QPainter::Antialiasing);

        if (kind == KindSection) {
            if (!compact) {
                int tx = 10;
                if (idx.data(RoleId).toString() == "bookmarks") {   // collapsible: chevron before the label
                    const bool open = idx.data(RoleActive).toBool();
                    th->glyph(open ? Theme::ChevronDown : Theme::ChevronRight, 10, th->muted())
                        .paint(p, QRect(r.left() + 8, r.center().y() + 4 - 5, 10, 10));
                    tx = 24;
                }
                p->setPen(th->muted());
                QFont sf = th->headerFont(10, QFont::DemiBold);
                sf.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
                p->setFont(sf);
                p->drawText(r.adjusted(tx, 8, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, idx.data().toString().toUpper());
            } else {
                p->setPen(th->hairline());
                p->drawLine(r.left() + 10, r.center().y(), r.right() - 10, r.center().y());
            }
            p->restore();
            return;
        }

        const bool active = idx.data(RoleActive).toBool();
        const bool isHover = hovered == idx;
        if (compact) {
            // Icons-only rail: no horizontal card, no label, no close button. A 36x32 rounded square centred on the
            // full viewport width (indentation ignored) carries the 18x18 favicon, so nothing is ever half cut.
            const int vw = m_tree->viewport()->width();
            const QRect sq((vw - 36) / 2, opt.rect.top() + (opt.rect.height() - 32) / 2, 36, 32);
            if (active || isHover) {
                QPainterPath path;
                path.addRoundedRect(QRectF(sq).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
                if (active && !th->dark()) p->fillPath(path.translated(0, 1), QColor(17, 19, 24, 16));
                p->fillPath(path, active ? th->selected() : th->hover());
                if (active) { p->setPen(QPen(th->hairline(), 1)); p->drawPath(path); }
            }
            const QIcon icon = idx.data(Qt::DecorationRole).value<QIcon>();
            const QRect ir(sq.center().x() - 9 + 1, sq.center().y() - 9 + 1, 18, 18);
            if (kind == KindGroup) {
                p->setPen(Qt::NoPen);
                p->setBrush(idx.data(RoleColor).value<QColor>());
                p->drawEllipse(QPointF(sq.center()) + QPointF(0.5, 0.5), 6, 6);
            } else if (!icon.isNull()) {
                if (idx.data(RoleSuspended).toBool()) p->setOpacity(0.55);
                icon.paint(p, ir);
                p->setOpacity(1.0);
            }
            if (idx.data(RolePlaying).toBool()) {        // tiny speaker badge, bottom-right of the square
                const QRectF b(sq.right() - 11, sq.bottom() - 11, 12, 12);
                p->setPen(QPen(th->hairline(), 1));
                p->setBrush(th->surface());
                p->drawEllipse(b);
                th->glyph(idx.data(RoleMuted).toBool() ? Theme::Mute : Theme::Volume, 8, th->text2())
                    .paint(p, b.adjusted(2, 2, -2, -2).toRect());
            }
            if (kind == KindPin && idx.data(RoleBadge).toInt() > 0) {
                p->setPen(Qt::NoPen);
                p->setBrush(th->accent());
                p->drawEllipse(QPointF(sq.right() - 4, sq.top() + 5), 3.5, 3.5);
            }
            p->restore();
            return;
        }
        if (active || isHover) {
            QPainterPath path;
            path.addRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 9, 9);
            // The open tab: a soft wash of the accent (no card, no shadow), as in the Mac sidebar.
            p->fillPath(path, active ? th->palette().accentSoft : th->hover());
            const double prog = idx.data(RoleProgress).toDouble();
            if (active && prog > 0.005 && !compact) {      // scroll progress: soft accent fill from the left
                p->save();
                p->setClipPath(path);
                QColor a = th->accent();
                a.setAlpha(th->dark() ? 46 : 22);
                p->fillRect(QRectF(r.left(), r.top(), r.width() * std::min(1.0, prog), r.height()), a);
                a.setAlpha(150);
                p->fillRect(QRectF(r.left(), r.bottom() - 1.5, r.width() * std::min(1.0, prog), 2), a);
                p->restore();
            }
        }

        int x = r.left() + (compact ? (r.width() - 16) / 2 : 10);   // 10px padding, 16px icon
        if (kind == KindFeedItem && !compact) x += 14;
        const QIcon icon = idx.data(Qt::DecorationRole).value<QIcon>();
        const bool suspended = idx.data(RoleSuspended).toBool();
        if (!icon.isNull()) {
            if (suspended) p->setOpacity(0.55);       // sleeping tab: favicon dimmed slightly
            icon.paint(p, QRect(x, r.center().y() - 8, 16, 16));
            p->setOpacity(1.0);
        }
        if (kind == KindGroup) {
            const QColor c = idx.data(RoleColor).value<QColor>();
            p->setBrush(c); p->setPen(Qt::NoPen);
            p->drawEllipse(QPointF(x + 8, r.center().y()), 5, 5);
        }
        if (kind == KindFeedItem && idx.data(RoleUnread).toBool()) {
            p->setBrush(QColor("#F26522")); p->setPen(Qt::NoPen);
            p->drawEllipse(QPointF(x - 7, r.center().y()), 3, 3);
        }

        if (!compact) {
            int right = r.right() - 8;
            const int badge = idx.data(RoleBadge).toInt();
            if (badge > 0) {
                const QString t = tr("%1 new").arg(badge);
                QFont bf = th->uiFont(10, QFont::DemiBold);
                const int w = QFontMetrics(bf).horizontalAdvance(t) + 12;
                QRect br(right - w, r.center().y() - 9, w, 18);
                p->setBrush(th->accent()); p->setPen(Qt::NoPen);
                p->drawRoundedRect(br, 9, 9);
                p->setFont(bf); p->setPen(Qt::white);
                p->drawText(br, Qt::AlignCenter, t);
                right = br.left() - 6;
            }
            if (kind == KindTab && (isHover || active)) {
                th->glyph(Theme::Close, 12, active && !isHover ? th->text2() : th->muted()).paint(p, closeRect(opt.rect).adjusted(4, 2, -4, -2));
                right = closeRect(opt.rect).left() - 2;
            }
            if (kind == KindTab && suspended && !isHover && !active) {   // sleeping tab: gentle "Asleep" tag
                QFont af = th->uiFont(11);
                const QString t = tr("Asleep");
                const int w = QFontMetrics(af).horizontalAdvance(t);
                p->setFont(af); p->setPen(th->muted());
                p->drawText(QRect(right - w, r.top(), w, r.height()), Qt::AlignVCenter | Qt::AlignRight, t);
                p->setPen(Qt::NoPen); p->setBrush(th->muted());
                p->drawEllipse(QPointF(right - w - 7, r.center().y()), 2.2, 2.2);
                right -= w + 14;
            }
            if (idx.data(RolePlaying).toBool()) {
                const bool muted = idx.data(RoleMuted).toBool();
                th->glyph(muted ? Theme::Mute : Theme::Volume, 14, th->muted())
                    .paint(p, QRect(right - 16, r.center().y() - 7, 14, 14));
                right -= 20;
            }
            if (kind == KindNewTab) { p->setPen(th->muted()); }
            QFont f = kind == KindFolder || kind == KindGroup ? th->uiFont(13, QFont::Medium)
                      : active ? th->uiFont(13, QFont::DemiBold) : th->uiFont(13);
            if (kind == KindFeedItem) f = th->uiFont(12);
            p->setFont(f);
            p->setPen(kind == KindNewTab ? th->muted() : kind == KindFeedItem && !idx.data(RoleUnread).toBool() ? th->muted()
                      : suspended ? th->muted() : active || kind == KindFolder || kind == KindGroup ? th->text() : th->text2());
            const int tx = x + 16 + 8;
            const QString text = QFontMetrics(f).elidedText(idx.data().toString(), Qt::ElideRight, right - tx);
            p->drawText(QRect(tx, r.top(), right - tx, r.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
        }
        p->restore();
    }

private:
    SidebarTree* m_tree;
};

// ------------------------------------------------------------- preview card
static constexpr int RoleUrl = Qt::UserRole + 51;

static constexpr int RoleThumb = Qt::UserRole + 53;

// --------------------------------------------------------------------- tree
SidebarTree::SidebarTree(QWidget* parent) : QTreeWidget(parent) {
    setObjectName("Tree");
    setHeaderHidden(true);
    setRootIsDecorated(false);
    setIndentation(14);
    setMouseTracking(true);
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::NoFocus);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setDragEnabled(true);
    setAcceptDrops(true);
    setDropIndicatorShown(true);
    setDragDropMode(QAbstractItemView::DragDrop);
    setItemDelegate(new SidebarDelegate(this));
    setContextMenuPolicy(Qt::CustomContextMenu);
    setAnimated(true);
    viewport()->setAttribute(Qt::WA_Hover);
    m_previewTimer = new QTimer(this);
    m_previewTimer->setSingleShot(true);
    m_previewTimer->setInterval(350);
    connect(m_previewTimer, &QTimer::timeout, this, &SidebarTree::showPreview);
}

void SidebarTree::showPreview() {
    if (!TabPreview::enabled() || !m_previewIdx.isValid() || !underMouse() || QApplication::activePopupWidget() || QApplication::mouseButtons()) return;
    QStringList state;
    if (m_previewIdx.data(RoleActive).toBool()) state << tr("Active tab");
    if (m_previewIdx.data(RolePlaying).toBool()) state << (m_previewIdx.data(RoleMuted).toBool() ? tr("Muted") : tr("Playing audio"));
    if (m_previewIdx.data(RoleSuspended).toBool()) state << tr("Sleeping · memory freed");
    TabPreview::Data d;
    d.icon = m_previewIdx.data(Qt::DecorationRole).value<QIcon>();
    d.title = m_previewIdx.data().toString();
    d.url = m_previewIdx.data(RoleUrl).toString();
    d.state = state.join("  ·  ");
    d.thumb = m_previewIdx.data(RoleThumb).value<QPixmap>();
    const QRect r = visualRect(m_previewIdx);
    TabPreview::show(viewport()->mapToGlobal(QPoint(viewport()->width() + 6, r.top() - 8)), d);
}

void SidebarTree::hidePreview() {
    m_previewTimer->stop();
    TabPreview::hide();
}

void SidebarTree::wheelEvent(QWheelEvent* e) {
    hidePreview();
    QTreeWidget::wheelEvent(e);
}

bool SidebarTree::viewportEvent(QEvent* e) {
    if (e->type() == QEvent::ToolTip) {
        auto* he = static_cast<QHelpEvent*>(e);
        const QModelIndex idx = indexAt(he->pos());
        const int kind = idx.isValid() ? idx.data(RoleKind).toInt() : 0;
        // Tabs get the hover preview card; everything else in the 52px rail gets its full name as a tooltip.
        if (m_compact && idx.isValid() && kind != KindTab && kind != KindSection && kind != KindFeedItem)
            QToolTip::showText(he->globalPos(), idx.data().toString(), viewport(), visualRect(idx));
        else QToolTip::hideText();
        return true;
    }
    return QTreeWidget::viewportEvent(e);
}

void SidebarTree::setCompact(bool c) {
    m_compact = c;
    setIndentation(c ? 0 : 14);
    doItemsLayout();
}

void SidebarTree::mousePressEvent(QMouseEvent* e) {
    hidePreview();
    m_previewIdx = QModelIndex();
    if (auto* item = itemAt(e->pos()); item && item->data(0, RoleKind).toInt() == KindTab && !m_compact) {
        if (SidebarDelegate::closeRect(visualItemRect(item)).contains(e->pos()) && e->button() == Qt::LeftButton) {
            emit closeClicked(item);
            return;
        }
    }
    // Speaker on a tab that plays audio: mute / unmute without switching to it.
    if (auto* item = itemAt(e->pos()); item && item->data(0, RoleKind).toInt() == KindTab && item->data(0, RolePlaying).toBool()
        && e->button() == Qt::LeftButton) {
        const QRect row = visualItemRect(item);
        const QRect hit = m_compact ? SidebarDelegate::compactSpeakerRect(row, viewport()->width())
                                    : SidebarDelegate::speakerRect(row);
        if (hit.contains(e->pos())) { emit muteClicked(item); return; }
    }
    if (e->button() == Qt::MiddleButton) {
        if (auto* item = itemAt(e->pos()); item && item->data(0, RoleKind).toInt() == KindTab) {
            emit closeClicked(item);
            return;
        }
    }
    QTreeWidget::mousePressEvent(e);
}

void SidebarTree::mouseMoveEvent(QMouseEvent* e) {
    auto* d = static_cast<SidebarDelegate*>(itemDelegate());
    const QModelIndex idx = indexAt(e->pos());
    if (d->hovered != idx) { d->hovered = idx; viewport()->update(); }
    const bool tabRow = idx.isValid() && idx.data(RoleKind).toInt() == KindTab && e->buttons() == Qt::NoButton;
    if (!tabRow) { hidePreview(); m_previewIdx = QModelIndex(); }
    else if (QPersistentModelIndex(idx) != m_previewIdx) {
        hidePreview();
        m_previewIdx = idx;
        m_previewTimer->start();
    }
    QTreeWidget::mouseMoveEvent(e);
}

void SidebarTree::leaveEvent(QEvent* e) {
    hidePreview();
    m_previewIdx = QModelIndex();
    static_cast<SidebarDelegate*>(itemDelegate())->hovered = QModelIndex();
    viewport()->update();
    QTreeWidget::leaveEvent(e);
}

void SidebarTree::startDrag(Qt::DropActions) {
    auto* item = currentItem();
    if (!item) return;
    const int kind = item->data(0, RoleKind).toInt();
    if (kind != KindTab && kind != KindPin) return;
    auto* mime = new QMimeData;
    mime->setData(kind == KindTab ? kTabMime : kPinMime, item->data(0, RoleId).toString().toUtf8());
    mime->setUrls({}); // no URL: keeps WebView2 from treating it as a link drop
    auto* drag = new QDrag(this);
    drag->setMimeData(mime);
    drag->setPixmap(item->icon(0).pixmap(24, 24));
    if (kind == KindTab) emit tabDragStarted(item->data(0, RoleId).toString());
    const Qt::DropAction act = drag->exec(Qt::MoveAction);
    if (kind == KindTab) emit tabDragFinished();
    // Dropped outside every window of the app: tear the tab off into a new window.
    if (kind == KindTab && act == Qt::IgnoreAction && !QApplication::topLevelAt(QCursor::pos()))
        emit tabDraggedOut(item->data(0, RoleId).toString());
}

void SidebarTree::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasFormat(kTabMime) || e->mimeData()->hasFormat(kPinMime)) e->acceptProposedAction();
    else e->ignore();
}

void SidebarTree::dragMoveEvent(QDragMoveEvent* e) {
    QTreeWidget::dragMoveEvent(e);
    e->acceptProposedAction();
}

void SidebarTree::dropEvent(QDropEvent* e) {
    auto* target = itemAt(e->position().toPoint());
    const int kind = target ? target->data(0, RoleKind).toInt() : 0;
    const QString targetId = target ? target->data(0, RoleId).toString() : QString();
    const bool inPins = target && (kind == KindFolder || kind == KindPin ||
                                   (kind == KindSection && targetId == "pins"));
    if (e->mimeData()->hasFormat(kTabMime)) {
        const QString tabId = QString::fromUtf8(e->mimeData()->data(kTabMime));
        if (inPins) {
            QString folder = kind == KindFolder ? targetId
                           : kind == KindPin ? Workspace::instance()->pin(targetId).folderId : QString();
            emit tabDroppedOnFolder(tabId, folder);
        } else if (kind == KindGroup) {
            emit tabDroppedOnGroup(tabId, targetId);
        } else if (kind == KindTab || (kind == KindSection && targetId == "tabs")) {
            const QString g = target->parent() && target->parent()->data(0, RoleKind).toInt() == KindGroup
                                  ? target->parent()->data(0, RoleId).toString() : QString();
            emit tabDroppedOnGroup(tabId, g);
        }
    } else if (e->mimeData()->hasFormat(kPinMime)) {
        const QString pinId = QString::fromUtf8(e->mimeData()->data(kPinMime));
        if (kind == KindFolder && !Workspace::instance()->folder(targetId).isLive()) emit pinDroppedOnFolder(pinId, targetId);
        else if (kind == KindSection && targetId == "pins") emit pinDroppedOnFolder(pinId, QString());
    }
    e->acceptProposedAction();
}

// ------------------------------------------------------------------ sidebar
static QToolButton* chromeButton(Theme::Glyph g, const QString& tip, QWidget* parent) {
    auto* b = new QToolButton(parent);
    b->setObjectName("Chrome");
    b->setIcon(Theme::instance()->glyph(g, 16));
    b->setIconSize({16, 16});
    b->setAccessibleName(tip);      // no hover-title label over the nav buttons
    b->setAutoRaise(true);
    b->setFixedSize(28, 28);
    return b;
}

namespace {
// The Atlas name at the top of the sidebar: the compass mark in the accent colour and the word, as on the Mac.
class BrandRow : public QWidget {
public:
    explicit BrandRow(QWidget* parent) : QWidget(parent) {
        setFixedHeight(38);
        setProperty("dragRegion", true);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    }
protected:
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal y = (height() - 20) / 2.0;
        AtlasLogo::paint(p, QRectF(4, y, 20, 20), th->accent(), 1.8);
        QFont f = th->headerFont(17, QFont::DemiBold);
        p.setFont(f);
        p.setPen(th->text());
        p.drawText(QRect(32, 0, width() - 32, height()), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Atlas"));
    }
};
} // namespace

Sidebar::Sidebar(QWidget* parent) : QWidget(parent) {
    setObjectName("Sidebar");
    setAttribute(Qt::WA_StyledBackground);
    setProperty("dragRegion", true);
    setFocusPolicy(Qt::NoFocus);
    m_root = new QVBoxLayout(this);
    m_root->setContentsMargins(10, 0, 10, 0);   // top edge of the first row == top edge of the page card (the shell adds 8px)
    m_root->setSpacing(8);

    // Navigation row
    m_navRow = new QWidget(this);
    m_navRow->setProperty("dragRegion", true);
    m_navRow->setFixedHeight(28);
    auto* nav = new QHBoxLayout(m_navRow);
    nav->setContentsMargins(0, 0, 0, 0);
    nav->setSpacing(6);
    m_back = chromeButton(Theme::Back, tr("Back (Alt+Left)"), m_navRow);
    m_forward = chromeButton(Theme::Forward, tr("Forward (Alt+Right)"), m_navRow);
    auto* reloadBtn = chromeButton(Theme::Refresh, tr("Reload (F5)"), m_navRow);
    m_boostBtn = chromeButton(Theme::Boost, tr("Site Boosts"), m_navRow);
    m_foldBtn = chromeButton(Theme::Sidebar, tr("Hide sidebar (Ctrl+Alt+S)"), m_navRow);
    nav->addWidget(m_foldBtn);
    nav->addWidget(m_back); nav->addWidget(m_forward); nav->addWidget(reloadBtn);
    nav->addStretch();
    nav->addWidget(m_boostBtn);
    connect(m_back, &QToolButton::clicked, this, &Sidebar::back);
    connect(m_forward, &QToolButton::clicked, this, &Sidebar::forward);
    connect(reloadBtn, &QToolButton::clicked, this, &Sidebar::reload);
    connect(m_boostBtn, &QToolButton::clicked, this, &Sidebar::boosts);
    connect(m_foldBtn, &QToolButton::clicked, this, &Sidebar::foldToggled);
    m_root->addWidget(m_navRow);
    // Icons-only rail: back / forward / reload stacked under the toggle.
    m_railNav = new QWidget(this);
    auto* rn = new QVBoxLayout(m_railNav);
    rn->setContentsMargins(0, 0, 0, 0);
    rn->setSpacing(4);
    for (auto [g, tip, sig] : {std::tuple{Theme::Back, tr("Back"), &Sidebar::back},
                               std::tuple{Theme::Forward, tr("Forward"), &Sidebar::forward},
                               std::tuple{Theme::Refresh, tr("Reload"), &Sidebar::reload}}) {
        auto* b = chromeButton(g, tip, m_railNav);
        connect(b, &QToolButton::clicked, this, sig);
        rn->addWidget(b, 0, Qt::AlignHCenter);
    }
    m_railNav->hide();
    m_root->addWidget(m_railNav);

    m_omniSlot = new QVBoxLayout;
    m_omniSlot->setContentsMargins(0, 0, 0, 0);
    m_root->addLayout(m_omniSlot);

    m_commandBtn = new QPushButton(Theme::instance()->glyph(Theme::Search, 14, Theme::instance()->muted()),
                                   tr("  New Tab / Command Bar  (Ctrl+K)"), this);
    m_commandBtn->setObjectName("Flat");
    connect(m_commandBtn, &QPushButton::clicked, this, &Sidebar::commandBar);
    m_commandBtn->hide();      // the omnibox pill replaces the old "Command Bar" button (Ctrl+K still opens the palette)

    m_brand = new BrandRow(this);
    m_root->addWidget(m_brand);

    // Workspace pills: Personal · Work · Study (each with its own cookie jar), Ctrl+1..3.
    m_wsRow = new QWidget(this);
    m_wsRow->setProperty("dragRegion", true);
    m_wsLay = new QHBoxLayout(m_wsRow);
    m_wsLay->setContentsMargins(0, 0, 0, 0);
    m_wsLay->setSpacing(4);
    m_switcher = new SpaceSwitcher(m_wsRow);
    m_wsLay->addWidget(m_switcher);
    connect(m_switcher, &SpaceSwitcher::switchSpace, this, &Sidebar::switchSpace);
    connect(m_switcher, &SpaceSwitcher::editSpace, this, &Sidebar::editSpace);
    connect(m_switcher, &SpaceSwitcher::newSpace, this, &Sidebar::newSpace);
    m_root->addWidget(m_wsRow);

    m_favs = new FavoritesGrid(this);
    m_root->addWidget(m_favs);
    connect(m_favs, &FavoritesGrid::openRequested, this, &Sidebar::openPin);
    connect(m_favs, &FavoritesGrid::contextRequested, this, &Sidebar::favoriteMenu);
    connect(m_favs, &FavoritesGrid::reordered, this, [](const QStringList& ids) { Workspace::instance()->setFavoriteOrder(ids); });
    connect(m_favs, &FavoritesGrid::tabDropped, this, &Sidebar::tabToFavorite);

    m_tree = new SidebarTree(this);
    m_root->addWidget(m_tree, 1);
    connect(m_tree, &QTreeWidget::itemClicked, this, &Sidebar::onItemClicked);
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, &Sidebar::onContextMenu);
    connect(m_tree, &SidebarTree::closeClicked, this, [this](QTreeWidgetItem* it) {
        emit closeTab(it->data(0, RoleId).toString());
    });
    connect(m_tree, &SidebarTree::muteClicked, this, [this](QTreeWidgetItem* it) {
        emit muteTab(it->data(0, RoleId).toString());
    });
    connect(m_tree, &SidebarTree::tabDroppedOnFolder, this, &Sidebar::pinTab);
    connect(m_tree, &SidebarTree::tabDroppedOnGroup, this, &Sidebar::moveTabToGroup);
    connect(m_tree, &SidebarTree::pinDroppedOnFolder, this, [](const QString& pinId, const QString& folderId) {
        Pin p = Workspace::instance()->pin(pinId);
        p.folderId = folderId;
        Workspace::instance()->updatePin(p);
    });
    connect(m_tree, &SidebarTree::tabDragStarted, this, &Sidebar::tabDragStarted);
    connect(m_tree, &SidebarTree::tabDragFinished, this, &Sidebar::tabDragFinished);
    connect(m_tree, &SidebarTree::tabDraggedOut, this, &Sidebar::tabDraggedOut);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it) {
        if (it && it->data(0, RoleKind).toInt() == KindTab) startRename(it->data(0, RoleId).toString());
    });
    connect(m_tree, &QTreeWidget::itemExpanded, this, [](QTreeWidgetItem* it) {
        if (it->data(0, RoleKind).toInt() == KindFolder) {
            PinFolder f = Workspace::instance()->folder(it->data(0, RoleId).toString());
            if (f.collapsed) { f.collapsed = false; Workspace::instance()->updateFolder(f); }
        } else if (it->data(0, RoleKind).toInt() == KindGroup) {
            TabGroup g = Workspace::instance()->group(it->data(0, RoleId).toString());
            if (g.collapsed) { g.collapsed = false; Workspace::instance()->updateGroup(g); }
        }
    });
    connect(m_tree, &QTreeWidget::itemCollapsed, this, [](QTreeWidgetItem* it) {
        if (it->data(0, RoleKind).toInt() == KindFolder) {
            PinFolder f = Workspace::instance()->folder(it->data(0, RoleId).toString());
            if (!f.collapsed) { f.collapsed = true; Workspace::instance()->updateFolder(f); }
        } else if (it->data(0, RoleKind).toInt() == KindGroup) {
            TabGroup g = Workspace::instance()->group(it->data(0, RoleId).toString());
            if (!g.collapsed) { g.collapsed = true; Workspace::instance()->updateGroup(g); }
        }
    });

    // "New Tab" lives only as the last row of the tab list. (The old free-floating QPushButton was a child of the
    // sidebar with no layout slot, so whenever it was re-shown it painted at (0,0) on top of the toggle/back/forward.)

    m_mediaSlot = new QVBoxLayout;
    m_mediaSlot->setContentsMargins(0, 0, 0, 0);
    m_root->addLayout(m_mediaSlot);

    // Space switcher: name + coloured dots
    m_spaceBar = new QWidget(this);
    auto* sb = new QHBoxLayout(m_spaceBar);
    m_spaceBar->setObjectName("SpaceBar");
    m_spaceBar->setAttribute(Qt::WA_StyledBackground);
    m_spaceBar->setFixedHeight(40);
    m_spaceLay = sb;
    sb->setContentsMargins(12, 0, 10, 0);
    sb->setSpacing(6);
    m_spaceDot = new QLabel(m_spaceBar);
    m_spaceDot->setFixedSize(10, 10);
    sb->addWidget(m_spaceDot);
    m_spaceLabel = new QLabel(m_spaceBar);
    m_spaceLabel->setFont(Theme::instance()->headerFont(13, QFont::DemiBold));
    m_spaceLabel->setCursor(Qt::PointingHandCursor);
    sb->addWidget(m_spaceLabel, 1);
    m_dots = new QHBoxLayout;
    m_dots->setSpacing(6);
    sb->addLayout(m_dots);
    m_spaceBar->hide();   // Spaces stay reachable from the palette; the footer is now the account / profile switcher
    m_updatePill = new QPushButton(Theme::instance()->glyph(Theme::Download, 14, Theme::instance()->accent()), tr("  Update Ready"), this);
    m_updatePill->setObjectName("UpdatePill");
    m_updatePill->setCursor(Qt::PointingHandCursor);
    m_updatePill->setFocusPolicy(Qt::NoFocus);
    m_updatePill->setFont(Theme::instance()->uiFont(12, QFont::Medium));
    m_updatePill->setStyleSheet(QString("QPushButton#UpdatePill{background:%1;color:%2;border:none;"
                                "border-radius:14px;padding:5px 12px;text-align:left;margin:0 10px;}"
                                "QPushButton#UpdatePill:hover{background:%3;}")
                                    .arg(Theme::instance()->accentSoft().name(), Theme::instance()->accent().name(), Theme::instance()->accentSoft().darker(106).name()));
    m_updatePill->hide();
    connect(m_updatePill, &QPushButton::clicked, this, &Sidebar::updateClicked);
    m_root->addWidget(m_updatePill);
    // Bottom dock, as on the Mac: the places people open from anywhere, and the profile avatar at the end.
    m_dock = new QWidget(this);
    m_dock->setObjectName("SidebarDock");
    auto* dl = new QHBoxLayout(m_dock);
    dl->setContentsMargins(8, 4, 4, 6);
    dl->setSpacing(2);
    struct D { Theme::Glyph g; QString tip; std::function<void()> run; };
    const QList<D> docks{
        {Theme::Bookmark, tr("Bookmarks (Ctrl+Shift+B)"), [this] { emit openBookmarks(); }},
        {Theme::History, tr("History (Ctrl+H)"), [this] { emit openLibraryPage(QStringLiteral("history")); }},
        {Theme::Download, tr("Downloads (Ctrl+J)"), [this] { emit openLibraryPage(QStringLiteral("downloads")); }},
        {Theme::Settings, tr("Settings (Ctrl+,)"), [this] { emit settings(); }},
    };
    for (const D& d : docks) {
        auto* b = new QToolButton(m_dock);
        b->setObjectName("Chrome");
        b->setAutoRaise(true);
        b->setFixedSize(32, 32);
        b->setIconSize({17, 17});
        b->setIcon(Theme::instance()->glyph(d.g, 17, Theme::instance()->text2()));
        b->setProperty("dockGlyph", int(d.g));
        b->setToolTip(d.tip);
        b->setAccessibleName(d.tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, d.run);
        dl->addWidget(b);
        m_dockButtons << b;
    }
    dl->addStretch(1);
    m_account = new AccountBar(m_dock);
    m_account->setFixedWidth(44);
    dl->addWidget(m_account);
    connect(Theme::instance(), &Theme::changed, m_dock, [this] {
        for (QToolButton* b : m_dockButtons)
            b->setIcon(Theme::instance()->glyph(Theme::Glyph(b->property("dockGlyph").toInt()), 17, Theme::instance()->text2()));
    });
    m_root->addSpacing(2);
    m_root->addWidget(m_dock);

    setMinimumWidth(0);              // no lock: the shell animates the sidebar all the way to 0px when it folds away
    m_bookmarksOpen = Database::setting("ui.bookmarksOpen", true).toBool();
    connect(Workspace::instance(), &Workspace::spacesChanged, this, &Sidebar::buildSpaces);
    connect(Workspace::instance(), &Workspace::currentSpaceChanged, this, &Sidebar::buildSpaces);
    connect(Theme::instance(), &Theme::changed, this, &Sidebar::buildSpaces);
    buildSpaces();
}

void Sidebar::setTabProgress(const QString& tabId, double prog) {
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if ((*it)->data(0, RoleKind).toInt() == KindTab && (*it)->data(0, RoleId).toString() == tabId) {
            (*it)->setData(0, RoleProgress, prog);
            return;
        }
        ++it;
    }
}

QList<SlotTarget> Sidebar::slotTargets() const {
    QList<SlotTarget> out;
    if (!isVisible()) return out;
    if (m_favs && m_favs->isVisible())
        for (const auto& [id, rect] : m_favs->tileRects()) out.push_back({SlotTarget::Favorite, id, rect});
    QTreeWidgetItemIterator it(m_tree);
    const QRect vp(m_tree->viewport()->mapToGlobal(QPoint(0, 0)), m_tree->viewport()->size());
    while (*it) {
        QTreeWidgetItem* item = *it;
        ++it;
        const int kind = item->data(0, RoleKind).toInt();
        if (kind != KindTab && kind != KindNewTab) continue;
        bool hidden = false;
        for (auto* p = item->parent(); p; p = p->parent()) if (!p->isExpanded()) hidden = true;
        if (hidden || item->isHidden()) continue;
        const QRect r = m_tree->visualItemRect(item);
        if (r.isEmpty()) continue;
        const QRect g(m_tree->viewport()->mapToGlobal(r.topLeft()), r.size());
        if (!vp.intersects(g)) continue;
        out.push_back({kind == KindTab ? SlotTarget::Tab : SlotTarget::NewTab,
                       kind == KindTab ? item->data(0, RoleId).toString() : QString(), g});
    }
    return out;
}

void Sidebar::setUpdateAvailable(const QString& version) {
    if (!m_updatePill) return;
    m_updatePill->setVisible(!version.isEmpty());
    m_updatePill->setToolTip(version.isEmpty() ? QString() : tr("A new build is ready: %1 · click to download").arg(version));
}

// Double-click a tab: inline rename editor over the row (Enter saves, Esc cancels, empty restores the page title).
void Sidebar::startRename(const QString& tabId) {
    QTreeWidgetItem* target = nullptr;
    QTreeWidgetItemIterator it(m_tree);
    while (*it) {
        if ((*it)->data(0, RoleKind).toInt() == KindTab && (*it)->data(0, RoleId).toString() == tabId) { target = *it; break; }
        ++it;
    }
    if (!target) return;
    if (m_renameEdit) m_renameEdit->deleteLater();
    auto* th = Theme::instance();
    auto* e = new QLineEdit(m_tree->viewport());
    m_renameEdit = e;
    e->setText(target->text(0));
    e->setFont(th->uiFont(13, QFont::DemiBold));
    e->setStyleSheet(QString("QLineEdit{background:%1;border:1px solid %2;border-radius:8px;padding:0 8px 0 32px;}")
                         .arg(th->surface().name(), th->accent().name()));
    e->setGeometry(m_tree->visualItemRect(target).adjusted(2, 1, -2, -1));
    e->selectAll();
    e->show();
    e->setFocus();
    auto done = std::make_shared<bool>(false);
    connect(e, &QLineEdit::returnPressed, this, [this, e, tabId, done] {
        if (*done) return;
        *done = true;
        emit renameTab(tabId, e->text().trimmed());
        e->deleteLater();
    });
    connect(e, &QLineEdit::editingFinished, this, [e, done] { if (!*done) { *done = true; e->deleteLater(); } });
    e->installEventFilter(this);
}

bool Sidebar::eventFilter(QObject* o, QEvent* e) {
    if (o == m_renameEdit && e->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(e)->key() == Qt::Key_Escape) {
        m_renameEdit->deleteLater();      // cancel: editingFinished only closes the editor, it never renames
        return true;
    }
    if (o == m_renameEdit && e->type() == QEvent::FocusOut) m_renameEdit->deleteLater();   // clicked elsewhere: cancel
    return QWidget::eventFilter(o, e);
}

void Sidebar::openAccountSwitcher() { if (m_account) m_account->openPopover(); }

void Sidebar::setNavState(bool canBack, bool canForward) {
    m_back->setEnabled(canBack);
    m_forward->setEnabled(canForward);
}

void Sidebar::setTopTabsMode(bool on) {
    m_topTabs = on;
    m_navRow->setVisible(!on && !m_headerMode);
    if (m_brand) m_brand->setVisible(!on && m_mode == Mode::Expanded);
}

void Sidebar::setBookmarksOpen(bool open) {
    if (m_bookmarksOpen == open) return;
    m_bookmarksOpen = open;
    Database::setSetting("ui.bookmarksOpen", open);
    emit bookmarksToggled(open);          // MainWindow rebuilds the tree with the live tab list
}

void Sidebar::setHeaderMode(bool on) {
    m_headerMode = on;
    setMode(m_mode);
}

QPoint Sidebar::boostsAnchorGlobal() const {
    return m_boostBtn ? m_boostBtn->mapToGlobal(QPoint(0, m_boostBtn->height())) : QPoint();
}

void Sidebar::setExpandedWidth(int w) {
    m_expandedWidth = std::clamp(w, 150, 420);
    if (m_mode == Mode::Expanded) setFixedWidth(m_expandedWidth);
}

void Sidebar::setMode(Mode m) {
    m_mode = m;
    const bool expanded = m == Mode::Expanded;
    m_navRow->setVisible(!m_topTabs && !m_headerMode);   // header bar owns toggle/back/forward/reload when on
    for (auto* b : m_navRow->findChildren<QToolButton*>()) b->setVisible(expanded || b == m_foldBtn);
    if (auto* nl = qobject_cast<QHBoxLayout*>(m_navRow->layout())) nl->setAlignment(m_foldBtn, expanded ? Qt::Alignment() : Qt::AlignHCenter);
    m_spaceLabel->setVisible(expanded);
    m_spaceDot->setVisible(true);
    m_spaceLay->setContentsMargins(expanded ? 12 : 0, 0, expanded ? 10 : 0, 0);
    m_spaceLay->setAlignment(m_spaceDot, expanded ? Qt::Alignment() : Qt::AlignHCenter);
    // The address pill and Space dots need room; in the 52px strip they would overlap.
    for (int i = 0; i < m_omniSlot->count(); ++i)
        if (auto* w = m_omniSlot->itemAt(i)->widget()) w->setVisible(expanded && !m_topTabs ? true : (m_topTabs ? w->isVisible() : false));
    for (int i = 0; i < m_dots->count(); ++i)
        if (auto* w = m_dots->itemAt(i)->widget()) w->setVisible(expanded);
    m_tree->setCompact(!expanded);
    if (m_wsRow) m_wsRow->setVisible(!m_topTabs);
    if (m_brand) m_brand->setVisible(expanded && !m_topTabs);
    if (m_switcher) m_switcher->setVertical(!expanded);
    m_root->setContentsMargins(expanded ? 10 : 4, 0, expanded ? 10 : 4, 0);
    setFixedWidth(m == Mode::Compact ? kCompactWidth : m_expandedWidth);
    if (m_railNav) m_railNav->setVisible(!expanded && m != Mode::Hidden && !m_topTabs && !m_headerMode);
    if (m_favs) m_favs->setRail(!expanded);
    // The dock: four places plus the avatar when expanded; in the icon rail only the avatar, centred.
    for (QToolButton* b : m_dockButtons) b->setVisible(expanded);
    if (m_account) {
        if (expanded) m_account->setFixedWidth(44);
        else { m_account->setMinimumWidth(0); m_account->setMaximumWidth(QWIDGETSIZE_MAX); }
        m_account->update();
    }
    if (m_dock && m_dock->layout()) m_dock->layout()->setContentsMargins(expanded ? 8 : 0, 4, expanded ? 4 : 0, 6);
    // Visibility belongs to the shell (MainWindow::applyShellLayout / the Ctrl+S animation). Re-showing here was what
    // snapped a just-collapsed sidebar straight back open at full width.
    if (m == Mode::Hidden) hide();
}

BrowserTab* Sidebar::tabForPin(const QString& pinId, const QList<BrowserTab*>& tabs) const {
    for (auto* t : tabs) if (t->pinId() == pinId) return t;
    return nullptr;
}

static QIcon dotIcon(const QColor& c) {
    QPixmap pm(16, 16);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(QPointF(4, 4), 3.2, 3.2);
    return QIcon(pm);
}

QList<QRect> Sidebar::workspacePillRects() const {
    if (!m_wsRow || !m_wsRow->isVisible() || !m_switcher) return {};
    return m_switcher->chipRects();
}

void Sidebar::buildSpaces() {
    auto* ws = Workspace::instance();
    const Space cur = ws->currentSpace();
    // The Space switcher paints itself and adapts to the width (names when they fit, dots otherwise).
    if (m_switcher) m_switcher->refresh();
    if (m_wsRow) m_wsRow->setVisible(!m_topTabs);
    m_spaceLabel->setText(cur.name);
    m_spaceDot->setStyleSheet(QString("background:%1;border-radius:5px;").arg(cur.color.name()));
    while (auto* item = m_dots->takeAt(0)) { if (auto* w = item->widget()) { w->hide(); w->deleteLater(); } delete item; }
    for (const auto& s : ws->spaces()) {
        auto* dot = new QToolButton(m_spaceBar);
        dot->setFixedSize(12, 12);
        dot->setToolTip(s.name);
        const bool current = s.id == cur.id;
        dot->setStyleSheet(QString("QToolButton{border-radius:6px;background:%1;border:%2;}")
                               .arg(s.color.name(), current ? QString("2px solid %1").arg(Theme::instance()->surface().name())
                                                            : QString("1px solid %1").arg(s.color.name())));
        connect(dot, &QToolButton::clicked, this, [this, id = s.id] { emit switchSpace(id); });
        dot->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(dot, &QToolButton::customContextMenuRequested, this, [this, id = s.id] { emit editSpace(id); });
        m_dots->addWidget(dot);
    }
    auto* add = new QToolButton(m_spaceBar);
    add->setObjectName("Chrome");
    add->setIcon(Theme::instance()->glyph(Theme::Add, 12, Theme::instance()->muted()));
    add->setFixedSize(18, 18);
    add->setToolTip(tr("New Space"));
    connect(add, &QToolButton::clicked, this, &Sidebar::newSpace);
    m_dots->addWidget(add);
    if (m_mode != Mode::Expanded)
        for (int i = 0; i < m_dots->count(); ++i)
            if (auto* w = m_dots->itemAt(i)->widget()) w->hide();
}

void Sidebar::buildFavorites(const QString& spaceId, const QList<BrowserTab*>& tabs) {
    auto allFavs = Workspace::instance()->favorites(spaceId);
    QList<FavItem> items;
    QSet<QString> seen;
    for (const auto& f : allFavs) {                 // one tile per site
        const QString key = QUrl(f.url).host().remove(QStringLiteral("www.")).toLower() + QUrl(f.url).path();
        if (seen.contains(key)) continue;
        seen.insert(key);
        BrowserTab* open = tabForPin(f.id, tabs);
        FavItem it;
        it.id = f.id; it.title = f.title; it.url = f.url;
        it.icon = open && !open->icon().isNull() && !FaviconCache::lettersOnly() ? open->icon()
                                                                                  : FaviconCache::instance()->icon(QUrl(f.url), 22);
        if (open) {                                  // "(3) Inbox", "Inbox (3) - Gmail", "Telegram (12)"
            static const QRegularExpression unread(QStringLiteral(R"(\((\d{1,5})\+?\))"));
            const auto m = unread.match(open->title());
            if (m.hasMatch()) it.badge = m.captured(1).toInt();
        }
        it.open = open != nullptr;
        it.active = open && open == m_activeTab;
        items << it;
    }
    m_favs->setVisible(!items.isEmpty());
    m_favs->setItems(items);
}

void Sidebar::favoriteMenu(const QString& id, const QPoint& global) {
    const Pin p = Workspace::instance()->pin(id);
    if (p.id.isEmpty()) return;
    QMenu m;
    m.addAction(tr("Open in New Tab"), [this, id] { emit openPin(id, true); });
    m.addAction(tr("Open in Split View"), [this, id] { emit openPinInSplit(id); });
    m.addSeparator();
    m.addAction(tr("Edit Favorite…"), [this, p] {
        QStringList v;
        if (!CustomModalDialog::getFields(window(), tr("Edit Favorite"), tr("Change title and address for this pin"),
                                          {{tr("Name"), p.title, {}}, {tr("URL"), p.url, "https://"}}, &v, tr("Save Changes")))
            return;
        Pin x = p;
        if (!v[0].isEmpty()) x.title = v[0];
        if (!v[1].isEmpty()) x.url = QUrl::fromUserInput(v[1]).toString();
        Workspace::instance()->updatePin(x);           // the tile re-requests the favicon for the (new) host on rebuild
        if (x.url != p.url) FaviconCache::instance()->icon(QUrl(x.url), 22);
    });
    m.addAction(tr("Move to Regular Tabs"), [this, id] { emit favoriteToTab(id); });
    m.addSeparator();
    m.addAction(tr("Remove"), [id] { Workspace::instance()->removePin(id); });
    m.exec(global);
}

void Sidebar::addFolderChildren(QTreeWidgetItem* parent, const QString& spaceId, const QString& folderId,
                                const QList<BrowserTab*>& tabs, int topFilter) {
    auto* ws = Workspace::instance();
    for (const auto& f : ws->folders(spaceId)) {
        if (f.parentId != folderId) continue;
        if (folderId.isEmpty() && topFilter == 1 && ws->isBookmarkRoot(f)) continue;
        if (folderId.isEmpty() && topFilter == 2 && !ws->isBookmarkRoot(f)) continue;
        auto* fi = new QTreeWidgetItem(parent, {f.name});
        fi->setData(0, RoleKind, KindFolder);
        fi->setData(0, RoleId, f.id);
        fi->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDropEnabled);
        if (f.isLive()) {
            fi->setIcon(0, Theme::feedIcon(16));
            const int unread = ws->unreadCount(f.id);
            fi->setData(0, RoleBadge, unread);
            for (const auto& item : ws->feedItems(f.id, 12)) {
                auto* ii = new QTreeWidgetItem(fi, {item.title});
                ii->setData(0, RoleKind, KindFeedItem);
                ii->setData(0, RoleId, item.id);
                ii->setData(0, RoleUnread, !item.read);
                ii->setToolTip(0, item.title);
                ii->setData(0, Qt::UserRole + 50, item.url);
            }
        } else {
            fi->setIcon(0, Theme::instance()->glyph(Theme::Folder, 16, Theme::instance()->muted()));
            addFolderChildren(fi, spaceId, f.id, tabs);
        }
        fi->setExpanded(!f.collapsed);
    }
    if (folderId.isEmpty() && topFilter == 2) return;     // the drawer holds only the bookmark folders
    for (const auto& p : ws->pins(spaceId)) {
        if (p.folderId != folderId || p.favorite) continue;   // favourites live in the grid only
        BrowserTab* open = tabForPin(p.id, tabs);
        auto* pi = new QTreeWidgetItem(parent, {p.title});
        pi->setData(0, RoleKind, KindPin);
        pi->setData(0, RoleId, p.id);
        pi->setIcon(0, open && !open->icon().isNull() && !FaviconCache::lettersOnly() ? open->icon() : FaviconCache::instance()->icon(QUrl(p.url)));
        pi->setToolTip(0, p.url);
        pi->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        if (open) {
            pi->setData(0, RolePlaying, open->isPlayingAudio());
            pi->setData(0, RoleMuted, open->view() && open->view()->isMuted());
        }
    }
}

void Sidebar::rebuild(const QList<BrowserTab*>& tabs, BrowserTab* active) {
    auto* ws = Workspace::instance();
    m_activeTab = active;
    const QString spaceId = ws->currentSpaceId();
    buildFavorites(spaceId, tabs);

    const int scroll = m_tree->verticalScrollBar()->value();
    m_tree->setUpdatesEnabled(false);
    m_tree->clear();

    // "Pinned": the user's own vertical pins and pin folders (imported bookmark folders are excluded).
    bool anyPinned = false;
    for (const auto& p : ws->pins(spaceId)) if (!p.favorite && !ws->isInBookmarks(p.folderId)) { anyPinned = true; break; }
    if (!anyPinned)
        for (const auto& f : ws->folders(spaceId)) if (!ws->isInBookmarks(f.id)) { anyPinned = true; break; }
    if (anyPinned) {      // hide the "PINNED" header when nothing is pinned vertically
        auto* pinsHeader = new QTreeWidgetItem(m_tree, {tr("Pinned")});
        pinsHeader->setData(0, RoleKind, KindSection);
        pinsHeader->setData(0, RoleId, "pins");
        pinsHeader->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
    }
    addFolderChildren(m_tree->invisibleRootItem(), spaceId, QString(), tabs, 1);

    // "Bookmarks": collapsible drawer with the imported Firefox / Chrome bookmark folders.
    if (!ws->bookmarkRoots(spaceId).isEmpty()) {
        auto* bmHeader = new QTreeWidgetItem(m_tree, {tr("Bookmarks")});
        bmHeader->setData(0, RoleKind, KindSection);
        bmHeader->setData(0, RoleId, "bookmarks");
        bmHeader->setData(0, RoleActive, m_bookmarksOpen);
        bmHeader->setToolTip(0, tr("Show / hide bookmarks (Ctrl+Shift+B)"));
        bmHeader->setFlags(Qt::ItemIsEnabled);
        if (m_bookmarksOpen) addFolderChildren(m_tree->invisibleRootItem(), spaceId, QString(), tabs, 2);
    }

    // Mark the pin whose tab is active
    if (active && !active->pinId().isEmpty()) {
        QTreeWidgetItemIterator it(m_tree);
        while (*it) {
            if ((*it)->data(0, RoleKind).toInt() == KindPin && (*it)->data(0, RoleId).toString() == active->pinId())
                (*it)->setData(0, RoleActive, true);
            ++it;
        }
    }

    if (!m_topTabs) {
        auto* tabsHeader = new QTreeWidgetItem(m_tree, {tr("Tabs")});
        tabsHeader->setData(0, RoleKind, KindSection);
        tabsHeader->setData(0, RoleId, "tabs");
        tabsHeader->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);

        QHash<QString, QTreeWidgetItem*> groupItems;
        for (const auto& g : ws->groups(spaceId)) {
            auto* gi = new QTreeWidgetItem(m_tree, {g.name});
            gi->setData(0, RoleKind, KindGroup);
            gi->setData(0, RoleId, g.id);
            gi->setData(0, RoleColor, g.color);
            gi->setFlags(Qt::ItemIsEnabled | Qt::ItemIsDropEnabled);
            groupItems.insert(g.id, gi);
        }
        for (auto* t : tabs) {
            if (!t->pinId().isEmpty()) continue; // pinned tabs live under their pin
            QTreeWidgetItem* parent = groupItems.value(t->groupId(), nullptr);
            auto* ti = parent ? new QTreeWidgetItem(parent, {t->title()}) : new QTreeWidgetItem(m_tree, {t->title()});
            ti->setData(0, RoleKind, KindTab);
            ti->setData(0, RoleId, t->id());
            ti->setIcon(0, !t->icon().isNull() && !FaviconCache::lettersOnly() ? t->icon()
                           : t->isPrivate() ? Theme::instance()->glyph(Theme::Private, 16, Theme::instance()->muted())
                           : t->isBlank()   ? Theme::instance()->glyph(Theme::Globe, 16, Theme::instance()->text2())
                                            : FaviconCache::instance()->icon(t->url()));
            ti->setData(0, RoleActive, t == active);
            ti->setData(0, RolePlaying, t->isPlayingAudio());
            ti->setData(0, RoleMuted, t->view() && t->view()->isMuted());
            ti->setData(0, RoleSuspended, t->isSuspended() || (!t->view() && !t->isBlank()));
            ti->setData(0, RoleUrl, t->url().toDisplayString());
            if (!t->thumbnail().isNull()) ti->setData(0, RoleThumb, t->thumbnail());
            ti->setData(0, RoleProgress, t->scrollProgress());   // shown by the hover preview card (no plain tooltip)
            ti->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        }
        for (const auto& g : ws->groups(spaceId)) groupItems.value(g.id)->setExpanded(!g.collapsed);
        auto* nt = new QTreeWidgetItem(m_tree, {tr("New Tab")});     // same row geometry as every other tab
        nt->setData(0, RoleKind, KindNewTab);
        nt->setIcon(0, Theme::instance()->glyph(Theme::Add, 16, Theme::instance()->muted()));
        nt->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    }
    m_tree->setUpdatesEnabled(true);
    m_tree->verticalScrollBar()->setValue(scroll);
}

void Sidebar::onItemClicked(QTreeWidgetItem* item, int) {
    const int kind = item->data(0, RoleKind).toInt();
    const bool newTab = QApplication::keyboardModifiers() & Qt::ControlModifier;
    switch (kind) {
    case KindPin: emit openPin(item->data(0, RoleId).toString(), newTab); break;
    case KindTab:
        if (item->data(0, RoleActive).toBool()) emit scrollTopRequested(item->data(0, RoleId).toString());   // already active: back to top
        else emit activateTab(item->data(0, RoleId).toString());
        break;
    case KindNewTab: emit Sidebar::newTab(); break;
    case KindFeedItem:
        emit openFeedItem(item->data(0, RoleId).toLongLong(), item->data(0, Qt::UserRole + 50).toString());
        break;
    case KindFolder:
    case KindGroup: item->setExpanded(!item->isExpanded()); break;
    case KindSection:
        if (item->data(0, RoleId).toString() == "bookmarks") setBookmarksOpen(!m_bookmarksOpen);
        break;
    default: break;
    }
}

void Sidebar::onContextMenu(const QPoint& pos) {
    auto* item = m_tree->itemAt(pos);
    auto* ws = Workspace::instance();
    const QPoint global = m_tree->viewport()->mapToGlobal(pos);
    const QString spaceId = ws->currentSpaceId();
    QMenu m;
    const int kind = item ? item->data(0, RoleKind).toInt() : 0;
    const QString id = item ? item->data(0, RoleId).toString() : QString();

    auto askText = [this](const QString& title, const QString& label, const QString& def = {}) {
        bool ok = false;
        const QString t = CustomModalDialog::getText(window(), title, label, def, &ok);
        return ok ? t.trimmed() : QString();
    };

    if (kind == KindTab) { emit tabContextMenu(id, global); return; }
    if (kind == KindPin) {
        const Pin p = ws->pin(id);
        m.addAction(tr("Open in New Tab"), [this, id] { emit openPin(id, true); });
        m.addAction(tr("Add to Favorites"), [p] { Pin x = p; x.favorite = true; Workspace::instance()->updatePin(x); });
        m.addAction(tr("Rename…"), [p, askText] {
            const QString n = askText(tr("Rename Pin"), tr("Name"), p.title);
            if (!n.isEmpty()) { Pin x = p; x.title = n; Workspace::instance()->updatePin(x); }
        });
        m.addAction(tr("Edit URL…"), [p, askText] {
            const QString u = askText(tr("Edit Pin"), tr("URL"), p.url);
            if (!u.isEmpty()) { Pin x = p; x.url = QUrl::fromUserInput(u).toString(); Workspace::instance()->updatePin(x); }
        });
        QMenu* move = m.addMenu(tr("Move to Folder"));
        move->addAction(tr("(Top level)"), [p] { Pin x = p; x.folderId.clear(); Workspace::instance()->updatePin(x); });
        for (const auto& f : ws->folders(spaceId)) {
            if (f.isLive()) continue;
            move->addAction(f.name, [p, fid = f.id] { Pin x = p; x.folderId = fid; Workspace::instance()->updatePin(x); });
        }
        m.addSeparator();
        m.addAction(tr("Unpin"), [id] { Workspace::instance()->removePin(id); });
    } else if (kind == KindFolder) {
        const PinFolder f = ws->folder(id);
        if (f.isLive()) {
            m.addAction(tr("Refresh Feed"), [this, id] { emit refreshFeed(id); });
            m.addAction(tr("Mark All as Read"), [id] { Workspace::instance()->markFolderRead(id); });
            m.addAction(tr("Edit Feed URL…"), [f, askText] {
                const QString u = askText(tr("Live Folder"), tr("Feed URL"), f.feedUrl);
                if (!u.isEmpty()) { PinFolder x = f; x.feedUrl = u; Workspace::instance()->updateFolder(x); }
            });
        } else {
            m.addAction(tr("New Subfolder…"), [spaceId, id, askText] {
                const QString n = askText(tr("New Folder"), tr("Name"));
                if (!n.isEmpty()) Workspace::instance()->addFolder(spaceId, n, id);
            });
        }
        m.addAction(tr("Rename…"), [f, askText] {
            const QString n = askText(tr("Rename Folder"), tr("Name"), f.name);
            if (!n.isEmpty()) { PinFolder x = f; x.name = n; Workspace::instance()->updateFolder(x); }
        });
        m.addSeparator();
        m.addAction(tr("Delete Folder"), [id] { Workspace::instance()->removeFolder(id); });
    } else if (kind == KindFeedItem) {
        const QString url = item->data(0, Qt::UserRole + 50).toString();
        const qint64 itemId = item->data(0, RoleId).toLongLong();
        m.addAction(tr("Open"), [this, itemId, url] { emit openFeedItem(itemId, url); });
        m.addAction(tr("Mark as Read"), [itemId] { Workspace::instance()->markFeedItemRead(itemId); });
    } else if (kind == KindGroup) {
        const TabGroup g = ws->group(id);
        m.addAction(tr("Rename Group…"), [g, askText] {
            const QString n = askText(tr("Rename Group"), tr("Name"), g.name);
            if (!n.isEmpty()) { TabGroup x = g; x.name = n; Workspace::instance()->updateGroup(x); }
        });
        QMenu* colors = m.addMenu(tr("Color"));
        for (const auto& c : Workspace::palette()) {
            colors->addAction(Theme::letterIcon(" ", c, 12), c.name(), [g, c] {
                TabGroup x = g; x.color = c; Workspace::instance()->updateGroup(x);
            });
        }
        m.addSeparator();
        m.addAction(tr("Ungroup"), [id] { Workspace::instance()->removeGroup(id); });
    } else {
        m.addAction(tr("New Pin Folder…"), [spaceId, askText] {
            const QString n = askText(tr("New Folder"), tr("Name"));
            if (!n.isEmpty()) Workspace::instance()->addFolder(spaceId, n);
        });
        m.addAction(tr("New Live Folder (RSS/Atom)…"), [spaceId, askText] {
            const QString u = askText(tr("New Live Folder"), tr("Feed or site URL"));
            if (u.isEmpty()) return;
            const QString n = askText(tr("New Live Folder"), tr("Name"), QUrl::fromUserInput(u).host());
            Workspace::instance()->addFolder(spaceId, n.isEmpty() ? u : n, {}, QUrl::fromUserInput(u).toString());
        });
        m.addAction(tr("New Tab Group…"), [spaceId, askText] {
            const QString n = askText(tr("New Tab Group"), tr("Name"));
            const auto pal = Workspace::palette();
            if (!n.isEmpty())
                Workspace::instance()->addGroup(spaceId, n, pal[Workspace::instance()->groups(spaceId).size() % pal.size()]);
        });
    }
    if (!m.isEmpty()) m.exec(global);
}

} // namespace sb
