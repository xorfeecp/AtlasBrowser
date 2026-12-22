#include "ui/QuickSwitcher.h"
#include "ui/Controls.h"
#include "ui/Popovers.h"
#include <algorithm>
#include <cmath>
#include <QAction>
#include <QResizeEvent>
#include <QToolButton>
#include "ui/Theme.h"
#include "ui/Modal.h"
#include "features/Search.h"
#include <QApplication>
#include <QFocusEvent>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <QLabel>

namespace sb {

// ---------------------------------------------------------------- QuickList
static constexpr int RoleHeader = Qt::UserRole + 1;
static constexpr int RoleKindData = Qt::UserRole + 2;

class QuickDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex& idx) const override {
        return {10, idx.data(RoleHeader).toBool() ? 30 : 38};
    }
    void paint(QPainter* p, const QStyleOptionViewItem& opt, const QModelIndex& idx) const override {
        auto* th = Theme::instance();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const QRect r = opt.rect.adjusted(6, 1, -6, -1);
        if (idx.data(RoleHeader).toBool()) {
            QFont hf = th->headerFont(10, QFont::DemiBold);
            hf.setLetterSpacing(QFont::AbsoluteSpacing, 0.6);
            p->setFont(hf);
            p->setPen(th->muted());
            p->drawText(r.adjusted(8, 8, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, idx.data().toString().toUpper());
            p->restore();
            return;
        }
        const bool sel = opt.state & QStyle::State_Selected;
        if (sel) {
            QPainterPath path; path.addRoundedRect(r, 9, 9);
            p->fillPath(path, th->fill());
        }
        idx.data(Qt::DecorationRole).value<QIcon>().paint(p, QRect(r.left() + 10, r.center().y() - 8, 16, 16));
        const QString detail = idx.data(Qt::UserRole).toString();
        const bool isCmd = idx.data(RoleKindData).toInt() == int(QuickEntry::Cmd);
        QFont tf = th->uiFont(13, sel ? QFont::Medium : QFont::Normal);
        QFont df = th->uiFont(isCmd ? 11 : 12, isCmd ? QFont::Medium : QFont::Normal);
        int detailW = 0;
        if (!detail.isEmpty())
            detailW = isCmd ? QFontMetrics(df).horizontalAdvance(detail) + 14
                            : std::min(QFontMetrics(df).horizontalAdvance(detail) + 8, r.width() / 2);
        const QRect textR(r.left() + 36, r.top(), r.width() - 48 - detailW, r.height());
        p->setFont(tf);
        p->setPen(th->text());
        p->drawText(textR, Qt::AlignVCenter | Qt::AlignLeft,
                    QFontMetrics(tf).elidedText(idx.data().toString(), Qt::ElideRight, textR.width()));
        if (!detail.isEmpty()) {
            p->setFont(df);
            if (isCmd) {   // right-aligned shortcut badge
                const QRect br(r.right() - detailW - 6, r.center().y() - 10, detailW, 20);
                p->setPen(Qt::NoPen);
                p->setBrush(sel ? th->surface() : th->fill());
                p->drawRoundedRect(br, 6, 6);
                p->setPen(th->text2());
                p->drawText(br, Qt::AlignCenter, detail);
            } else {
                p->setPen(th->muted());
                p->drawText(QRect(r.right() - detailW - 8, r.top(), detailW, r.height()), Qt::AlignVCenter | Qt::AlignRight,
                            QFontMetrics(df).elidedText(detail, Qt::ElideMiddle, detailW));
            }
        }
        p->restore();
    }
};

QuickList::QuickList(QWidget* parent) : QListWidget(parent) {
    setObjectName("Popup");
    setItemDelegate(new QuickDelegate(this));
    setFocusPolicy(Qt::NoFocus);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setUniformItemSizes(false);
    setMouseTracking(true);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
}

int QuickList::contentHeight() const {
    int h = 0;
    for (int r = 0; r < count(); ++r) h += item(r)->data(RoleHeader).toBool() ? 30 : 38;
    return h;
}

static QString sectionName(QuickEntry::Kind k) {
    switch (k) {
    case QuickEntry::Tab: return QObject::tr("Open Tabs");
    case QuickEntry::Pin: return QObject::tr("Pinned");
    case QuickEntry::History: return QObject::tr("History");
    case QuickEntry::Bookmark: return QObject::tr("Bookmarks");
    case QuickEntry::Cmd: return QObject::tr("Actions");
    case QuickEntry::Space: return QObject::tr("Spaces");
    case QuickEntry::Closed: return QObject::tr("Recently Closed");
    case QuickEntry::Go:
    case QuickEntry::Search:
    case QuickEntry::Suggestion: return QObject::tr("Search");
    }
    return {};
}

void QuickList::setEntries(const QList<QuickEntry>& entries) {
    m_entries = entries;
    m_rows.clear();
    clear();
    QString lastSection;
    for (int i = 0; i < entries.size(); ++i) {
        const auto& e = entries[i];
        if (m_sections) {
            const QString sec = sectionName(e.kind);
            if (sec != lastSection) {
                lastSection = sec;
                auto* h = new QListWidgetItem(sec);
                h->setData(RoleHeader, true);
                h->setFlags(Qt::ItemIsEnabled);
                addItem(h);
                m_rows.push_back(-1);
            }
        }
        auto* it = new QListWidgetItem(e.icon, e.title);
        it->setData(Qt::UserRole, e.detail);
        it->setData(RoleKindData, int(e.kind));
        addItem(it);
        m_rows.push_back(i);
    }
    for (int r = 0; r < count(); ++r) if (m_rows[r] >= 0) { setCurrentRow(r); break; }
}

QuickEntry QuickList::entry(int row) const {
    if (row < 0 || row >= m_rows.size() || m_rows[row] < 0) return {};
    return m_entries[m_rows[row]];
}

void QuickList::step(int delta) {
    if (!count()) return;
    int r = currentRow();
    for (int n = 0; n < count(); ++n) {
        r = (r + delta + count()) % count();
        if (m_rows[r] >= 0) break;
    }
    setCurrentRow(r);
}

// -------------------------------------------------------------- TabToSearch
struct ScopedEngine { const char* key; const char* name; const char* tpl; };
static const ScopedEngine kScoped[] = {
    {"youtube", "YouTube", "https://www.youtube.com/results?search_query=%s"},
    {"amazon", "Amazon", "https://www.amazon.com/s?k=%s"},
    {"github", "GitHub", "https://github.com/search?q=%s&type=repositories"},
    {"wikipedia", "Wikipedia", "https://en.wikipedia.org/wiki/Special:Search?search=%s"},
    {"reddit", "Reddit", "https://www.reddit.com/search/?q=%s"},
    {"google", "Google", "https://www.google.com/search?q=%s"},
};

bool TabToSearch::lookup(const QString& keyword, QString* name, QString* tpl) {
    const QString k = keyword.trimmed().toLower();
    if (k.size() < 2 || k.contains(' ')) return false;
    const ScopedEngine* hit = nullptr;
    int hits = 0;
    for (const auto& e : kScoped) {
        if (k == QLatin1String(e.key)) { hit = &e; hits = 1; break; }
        if (QString::fromLatin1(e.key).startsWith(k)) { hit = &e; ++hits; }   // "yout" + Tab also works
    }
    if (hits != 1 || !hit) return false;
    if (name) *name = QString::fromLatin1(hit->name);
    if (tpl) *tpl = QString::fromLatin1(hit->tpl);
    return true;
}

TabToSearch::TabToSearch(QLineEdit* edit) : QObject(edit), m_edit(edit) {
    edit->installEventFilter(this);   // installed last, so it sees Tab before the palette's own filter
}

QUrl TabToSearch::url(const QString& query) const {
    QString t = m_tpl;
    return QUrl(t.replace("%s", QString::fromUtf8(QUrl::toPercentEncoding(query.trimmed()))));
}

void TabToSearch::clear() {
    if (m_name.isEmpty()) return;
    m_name.clear();
    m_tpl.clear();
    if (m_pill) m_pill->hide();
    m_edit->setTextMargins(0, 0, 0, 0);
    m_edit->setPlaceholderText(m_placeholder);
    emit scopeChanged(false);
}

bool TabToSearch::eventFilter(QObject* o, QEvent* e) {
    if (o != m_edit) return false;
    if (e->type() == QEvent::FocusOut && active() && m_edit->text().isEmpty()) { clear(); return false; }
    if (e->type() != QEvent::KeyPress) return false;
    auto* k = static_cast<QKeyEvent*>(e);
    if (!active() && k->key() == Qt::Key_Tab && k->modifiers() == Qt::NoModifier) {
        QString name, tpl;
        if (!lookup(m_edit->text(), &name, &tpl)) return false;
        m_name = name;
        m_tpl = tpl;
        auto* th = Theme::instance();
        if (!m_pill) {
            m_pill = new QLabel(m_edit);
            m_pill->setAttribute(Qt::WA_TransparentForMouseEvents);
            m_pill->setStyleSheet(QString("QLabel{background:%1;color:%2;border:none;border-radius:8px;padding:1px 8px;}").arg(th->accentSoft().name(), th->accent().name()));
        }
        m_pill->setFont(th->uiFont(12, QFont::DemiBold));
        m_pill->setText(tr("Search %1:").arg(name));
        m_pill->adjustSize();
        m_edit->setTextMargins(0, 0, 0, 0);
        m_edit->clear();
        const int x0 = std::max(6, int(m_edit->inputMethodQuery(Qt::ImCursorRectangle).toRectF().left()));
        m_pill->move(x0, (m_edit->height() - m_pill->height()) / 2);
        m_pill->show();
        m_edit->setTextMargins(m_pill->width() + 6, 0, 0, 0);
        m_placeholder = m_edit->placeholderText();
        m_edit->setPlaceholderText(tr("Type to search %1").arg(name));
        emit scopeChanged(true);
        return true;
    }
    if (active() && k->key() == Qt::Key_Backspace && m_edit->text().isEmpty()) { clear(); return true; }
    if (active() && k->key() == Qt::Key_Escape && m_edit->text().isEmpty()) { clear(); return true; }
    return false;
}

// ------------------------------------------------------------------ Omnibox
Omnibox::Omnibox(QWidget* parent) : QLineEdit(parent) {
    setObjectName("Omnibox");
    setPlaceholderText(tr("Search or enter address"));
    // Part of the toolbar, not a box on it: at rest a soft tinted field in the canvas's own tone with no outline,
    // a shade deeper under the pointer, and only while you type the page's white with an accent ring.
    RoundedSurface::install(this, {[] { return 12.0; },
                                   [this] {
                                       auto* t = Theme::instance();
                                       if (hasFocus()) return t->dark() ? t->surface().lighter(118) : t->surface();
                                       return underMouse() ? t->fillHover() : t->fill();
                                   },
                                   [this] {
                                       if (!hasFocus()) return QColor(Qt::transparent);
                                       QColor a = Theme::instance()->accent();
                                       a.setAlpha(160);
                                       return a;
                                   }});
    setClearButtonEnabled(false);
    setFont(Theme::instance()->uiFont(13));

    // Leading padlock / site-info, trailing Boost + Reader quick actions.
    auto* th = Theme::instance();
    m_lock = addAction(th->glyph(Theme::Lock, 14, th->muted()), QLineEdit::LeadingPosition);
    m_lock->setToolTip(tr("Site information"));
    m_boost = addAction(th->glyph(Theme::Boost, 14, th->muted()), QLineEdit::TrailingPosition);
    m_boost->setToolTip(tr("Site Boosts (Ctrl+Shift+H)"));
    m_reader = addAction(th->glyph(Theme::Reading, 14, th->muted()), QLineEdit::TrailingPosition);
    m_reader->setToolTip(tr("Reader Mode (Ctrl+Shift+R)"));
    m_copy = addAction(th->glyph(Theme::Link, 14, th->muted()), QLineEdit::TrailingPosition);
    m_copy->setToolTip(tr("Copy Clean Link (Ctrl+Shift+C)"));
    m_star = addAction(th->glyph(Theme::Star, 14, th->muted()), QLineEdit::TrailingPosition);
    m_star->setToolTip(tr("Bookmark this page"));
    m_star->setVisible(false);
    connect(m_star, &QAction::triggered, this, &Omnibox::bookmarkClicked);
    m_qr = addAction(th->glyph(Theme::Qr, 14, th->muted()), QLineEdit::TrailingPosition);
    m_qr->setToolTip(tr("QR Code for this page"));
    m_key = addAction(th->glyph(Theme::Key, 14, th->muted()), QLineEdit::TrailingPosition);
    m_key->setToolTip(tr("Fill a saved password"));
    m_key->setVisible(false);
    m_translate = addAction(th->glyph(Theme::Translate, 14, th->muted()), QLineEdit::TrailingPosition);
    m_translate->setToolTip(tr("Translate this page"));
    m_translate->setVisible(false);
    connect(m_key, &QAction::triggered, this, &Omnibox::keyClicked);
    connect(m_translate, &QAction::triggered, this, &Omnibox::translateClicked);
    connect(m_copy, &QAction::triggered, this, &Omnibox::copyCleanClicked);
    connect(m_qr, &QAction::triggered, this, &Omnibox::qrClicked);
    m_scope = new TabToSearch(this);
    connect(m_scope, &TabToSearch::scopeChanged, this, [this] { m_popupWin->hide(); });
    m_zoomPill = new QToolButton(this);
    m_zoomPill->setObjectName("OmniZoom");
    m_zoomPill->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_zoomPill->setCursor(Qt::PointingHandCursor);
    m_zoomPill->setFocusPolicy(Qt::NoFocus);
    m_zoomPill->setFont(th->uiFont(11, QFont::DemiBold));
    m_zoomPill->hide();
    m_zoomPill->setToolTip(tr("Click to reset to 100% · right-click for zoom controls"));
    m_zoomPill->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_zoomPill, &QToolButton::clicked, this, &Omnibox::zoomPillClicked);
    connect(m_zoomPill, &QWidget::customContextMenuRequested, this, &Omnibox::zoomMenuRequested);
    connect(m_boost, &QAction::triggered, this, &Omnibox::boostClicked);
    connect(m_reader, &QAction::triggered, this, &Omnibox::readerClicked);
    connect(m_lock, &QAction::triggered, this, &Omnibox::boostClicked);
    connect(th, &Theme::changed, this, [this] {
        auto* t = Theme::instance();
        m_boost->setIcon(t->glyph(Theme::Boost, 14, t->muted()));
        m_reader->setIcon(t->glyph(Theme::Reading, 14, t->muted()));
        m_copy->setIcon(t->glyph(Theme::Link, 14, t->muted()));
        m_qr->setIcon(t->glyph(Theme::Qr, 14, t->muted()));
        m_key->setIcon(t->glyph(Theme::Key, 14, t->muted()));
        m_translate->setIcon(t->glyph(Theme::Translate, 14, t->muted()));
        setBookmarked(m_bookmarked);
        m_lock->setIcon(t->glyph(m_url.scheme() == "https" ? Theme::Lock : Theme::Globe, 14, t->muted()));
    });

    m_popupWin = new QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    m_popupWin->setAttribute(Qt::WA_TranslucentBackground);
    m_popupWin->setAttribute(Qt::WA_ShowWithoutActivating);
    auto* lay = new QVBoxLayout(m_popupWin);
    lay->setContentsMargins(0, 0, 0, 0);
    m_list = new QuickList(m_popupWin);
    lay->addWidget(m_list);
    connect(m_list, &QListWidget::itemClicked, this, [this] { activate(false); });

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(110);
    connect(&m_debounce, &QTimer::timeout, this, [this] { Search::instance()->requestSuggestions(text()); });
    connect(Search::instance(), &Search::suggestionsReady, this, [this](const QString& forText, const QStringList& s) {
        if (forText != text() || !hasFocus()) return;
        m_suggestions = s;
        refresh();
    });
    connect(this, &QLineEdit::textEdited, this, [this] {
        m_suggestions.clear();
        refresh();
        m_debounce.start();
    });
}

void Omnibox::setCurrentUrl(const QUrl& url) {
    m_url = url;
    auto* th = Theme::instance();
    m_lock->setIcon(th->glyph(url.scheme() == "https" ? Theme::Lock : Theme::Globe, 14, th->muted()));
    m_lock->setVisible(!url.isEmpty());
    m_boost->setVisible(url.scheme().startsWith("http"));
    m_reader->setVisible(url.scheme().startsWith("http"));
    m_copy->setVisible(url.scheme().startsWith("http"));
    m_qr->setVisible(url.scheme().startsWith("http"));
    m_translate->setVisible(m_wantTranslate && url.scheme().startsWith("http"));
    m_key->setVisible(m_wantKey && url.scheme().startsWith("http"));
    m_star->setVisible(m_starEnabled && (url.scheme().startsWith("http") || url.scheme() == "file"));
    if (m_zoomPill->isVisible()) QTimer::singleShot(0, this, &Omnibox::layoutZoomPill);
    if (!hasFocus()) {
        // Idle: show just the clean root domain ("youtube.com"); clicking or Ctrl+L reveals the full address to edit.
        setToolTip(url.isEmpty() ? QString() : url.toDisplayString(QUrl::RemoveUserInfo));
        showIdleText();
    }
}

// Idle text, shortened in the middle with an ellipsis to the room left by the icons and the zoom pill, so a long
// file or app address never ends in half a letter. Focus shows the full address again.
void Omnibox::showIdleText() {
    if (hasFocus()) return;
    QString shown;
    if (!m_url.isEmpty()) shown = m_url.scheme().startsWith("http") ? rootDomain(m_url.host()) : m_url.toDisplayString(QUrl::RemoveUserInfo);
    int left = 6, right = width() - 6;
    for (QObject* o : children())
        if (auto* w = qobject_cast<QWidget*>(o); w && !w->isWindow() && w->isVisible() && w != m_zoomPill && w->height() < height()) {
            if (w->x() < width() / 2) left = std::max(left, w->x() + w->width());
            else right = std::min(right, w->x());
        }
    if (m_zoomPill->isVisible()) right = std::min(right, m_zoomPill->x());
    setText(fontMetrics().elidedText(shown, Qt::ElideMiddle, std::max(40, right - left - 10)));
    setCursorPosition(0);
}

QString Omnibox::rootDomain(const QString& hostIn) {
    QString host = hostIn.toLower();
    if (host.isEmpty() || host.contains(':') || host.front().isDigit()) return host;      // IPs, IPv6, localhost:port
    const QStringList l = host.split('.', Qt::SkipEmptyParts);
    if (l.size() <= 2) return host;
    // co.uk, com.au, ac.jp, gov.uz …: a short second-level label under a two-letter country code keeps three labels
    static const QStringList sld{"co", "com", "net", "org", "gov", "ac", "edu", "ne", "or", "go", "gv", "mil"};
    const bool cc = l.last().size() == 2 && sld.contains(l.at(l.size() - 2));
    return l.mid(l.size() - (cc ? 3 : 2)).join('.');
}

void Omnibox::setTranslateVisible(bool on) {
    m_wantTranslate = on;
    m_translate->setVisible(on && m_url.scheme().startsWith("http"));
    if (m_zoomPill->isVisible()) QTimer::singleShot(0, this, &Omnibox::layoutZoomPill);
}

void Omnibox::setBookmarked(bool on) {
    m_bookmarked = on;
    auto* th = Theme::instance();
    m_star->setIcon(on ? th->glyph(Theme::Star, 14, th->accent()) : th->glyph(Theme::Star, 14, th->muted()));
    m_star->setToolTip(on ? tr("Edit bookmark") : tr("Bookmark this page"));
}

void Omnibox::setStarEnabled(bool on) {
    m_starEnabled = on;
    m_star->setVisible(on && (m_url.scheme().startsWith("http") || m_url.scheme() == "file"));
}

QRect Omnibox::starGlobalRect() const {
    for (QObject* o : m_star->associatedObjects())
        if (auto* w = qobject_cast<QWidget*>(o); w && w->parentWidget() == this && w->isVisible())
            return QRect(w->mapToGlobal(QPoint(0, 0)), w->size());
    return QRect(mapToGlobal(QPoint(width() - 28, 0)), QSize(28, height()));
}

void Omnibox::setKeyVisible(bool on) {
    m_wantKey = on;
    m_key->setVisible(on && m_url.scheme().startsWith("http"));
    if (m_zoomPill->isVisible()) QTimer::singleShot(0, this, &Omnibox::layoutZoomPill);
}

void Omnibox::setZoom(double z, bool autoFit) {
    const bool show = std::abs(z - 1.0) > 0.004;
    m_zoomPill->setText(QString("%1%").arg(qRound(z * 100)));
    // Hand-set zoom: accent pill. Auto-Fit: quiet outline, so it reads as "fitted", not "changed".
    auto* th = Theme::instance();
    m_zoomPill->setStyleSheet(QString("QToolButton#OmniZoom{background:%1;color:%2;border:1px solid %3;border-radius:9px;"
                                      "padding:0 7px;}QToolButton#OmniZoom:hover{background:%4;}")
        .arg(autoFit ? th->surface().name() : th->accentSoft().name(), autoFit ? th->text2().name() : th->accent().name(),
             th->hairline().name(), th->hover().name()));
    m_zoomPill->setVisible(show);
    if (show) QTimer::singleShot(0, this, &Omnibox::layoutZoomPill);
    else { setTextMargins(0, 0, 0, 0); showIdleText(); }
}

QRect Omnibox::zoomPillGlobalRect() const {
    return m_zoomPill->isVisible() ? QRect(m_zoomPill->mapToGlobal(QPoint(0, 0)), m_zoomPill->size())
                                   : QRect(mapToGlobal(QPoint(width() - 60, 0)), QSize(60, height()));
}

void Omnibox::resizeEvent(QResizeEvent* e) {
    QLineEdit::resizeEvent(e);
    if (m_zoomPill && m_zoomPill->isVisible()) QTimer::singleShot(0, this, &Omnibox::layoutZoomPill);
    else QTimer::singleShot(0, this, &Omnibox::showIdleText);
}

// Sit just left of the visible trailing action buttons (Boost / Reader / Link / QR), vertically centred.
void Omnibox::layoutZoomPill() {
    if (!m_zoomPill->isVisible()) return;
    int right = width() - 6;
    for (QAction* a : {m_boost, m_reader, m_copy, m_qr, m_key, m_translate, m_star}) {
        if (!a->isVisible()) continue;
        for (QObject* o : a->associatedObjects())
            if (auto* w = qobject_cast<QWidget*>(o); w && w->parentWidget() == this && w->isVisible())
                right = std::min(right, w->x() - 2);
    }
    const QSize sh = m_zoomPill->sizeHint();
    const int h = std::min(18, height() - 6);
    m_zoomPill->setGeometry(right - sh.width(), (height() - h) / 2, sh.width(), h);
    m_zoomPill->raise();
    setTextMargins(0, 0, sh.width() + 6, 0);   // the address ends before the pill instead of running under it
    showIdleText();
}

void Omnibox::mousePressEvent(QMouseEvent* e) {
    // Idle, the pill only shows the root domain: a click reveals the full address in place, all selected, ready to edit
    // (same as Ctrl+L). Ctrl+K still opens the command palette.
    if (!hasFocus() && e->button() == Qt::LeftButton) {
        e->accept();
        focusAndSelect();
        return;
    }
    QLineEdit::mousePressEvent(e);
}

void Omnibox::focusAndSelect() {
    setFocus(Qt::ShortcutFocusReason);
    selectAll();
}

void Omnibox::focusInEvent(QFocusEvent* e) {
    if (!m_url.isEmpty()) setText(m_url.toDisplayString(QUrl::RemoveUserInfo));
    QLineEdit::focusInEvent(e);
    QTimer::singleShot(0, this, &QLineEdit::selectAll);
}

void Omnibox::focusOutEvent(QFocusEvent* e) {
    QLineEdit::focusOutEvent(e);
    m_scope->clear();
    m_popupWin->hide();
    setCurrentUrl(m_url);
}

void Omnibox::positionPopup() {
    const int rows = std::min(m_list->count(), 9);
    const int w = std::max(width(), 420);
    m_popupWin->resize(w, rows * 36 + 14);
    QPoint pos = mapToGlobal(QPoint(0, height() + 4));
    if (QScreen* s = screen()) {
        const QRect avail = s->availableGeometry();
        if (pos.x() + w > avail.right()) pos.setX(avail.right() - w);
    }
    m_popupWin->move(pos);
}

void Omnibox::refresh() {
    if (text().trimmed().isEmpty() || m_scope->active()) { m_popupWin->hide(); return; }
    m_list->setEntries(buildQuickEntries(text(), m_suggestions, m_tabs, true));
    if (!m_list->count()) { m_popupWin->hide(); return; }
    positionPopup();
    m_popupWin->show();
    m_popupWin->raise();
}

void Omnibox::activate(bool newTab) {
    if (m_scope->active()) {                       // "Search YouTube: lofi" -> the site's own search page
        if (text().trimmed().isEmpty()) return;
        const QuickEntry se{QuickEntry::Go, text().trimmed(), {}, m_scope->url(text()).toString(), {}};
        m_scope->clear();
        m_popupWin->hide();
        emit entryActivated(se, newTab);
        clearFocus();
        return;
    }
    QuickEntry e = m_popupWin->isVisible() && m_list->currentRow() >= 0 ? m_list->entry(m_list->currentRow())
                                                                        : QuickEntry{};
    if (e.title.isEmpty()) {
        const auto r = Search::instance()->resolve(text());
        if (r.kind == Search::Resolved::Command) e = {QuickEntry::Cmd, r.command, {}, QString(), {}};
        else e = {QuickEntry::Go, text(), {}, r.url.toString(), {}};
    }
    // "> new space Work": keep what the user typed as the command text
    if (e.kind == QuickEntry::Cmd && text().trimmed().startsWith('>')) e.title = text().trimmed().mid(1).trimmed();
    m_popupWin->hide();
    emit entryActivated(e, newTab);
    clearFocus();
}

void Omnibox::keyPressEvent(QKeyEvent* e) {
    switch (e->key()) {
    case Qt::Key_Down: if (m_popupWin->isVisible()) { m_list->step(1); return; } break;
    case Qt::Key_Up: if (m_popupWin->isVisible()) { m_list->step(-1); return; } break;
    case Qt::Key_Return:
    case Qt::Key_Enter: activate(e->modifiers() & Qt::AltModifier); return;
    case Qt::Key_Escape:
        if (m_popupWin->isVisible()) m_popupWin->hide();
        else { setCurrentUrl(m_url); clearFocus(); }
        return;
    default: break;
    }
    QLineEdit::keyPressEvent(e);
}

// ----------------------------------------------------------- CommandPalette
CommandPalette::CommandPalette(QWidget* owner)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_owner(owner) {
    setAttribute(Qt::WA_TranslucentBackground);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
    auto* card = new QWidget(this);      // transparent: the palette paints its own card (no QGraphicsEffect clipping)
    card->setObjectName("PaletteCard");
    outer->addWidget(card);
    m_card = card;
    auto* lay = new QVBoxLayout(card);
    lay->setContentsMargins(10, 10, 10, 10);
    lay->setSpacing(8);
    m_edit = new QLineEdit(card);
    m_edit->setObjectName("Omnibox");
    m_edit->setPlaceholderText(tr("Search, enter a URL, switch tabs, or type > for commands"));
    m_edit->setFont(Theme::instance()->uiFont(15));
    m_edit->setMinimumHeight(40);
    m_edit->installEventFilter(this);
    lay->addWidget(m_edit);
    m_list = new QuickList(card);
    m_list->setSections(true);
    m_list->setStyleSheet("QListWidget#Popup{border:none;padding:0;background:transparent;}");
    lay->addWidget(m_list);
    lay->addStretch(1);      // any spare height goes below the rows, so the field stays at the top of the card
    connect(m_list, &QListWidget::itemClicked, this, [this] {
        hide();
        emit entryActivated(m_list->entry(m_list->currentRow()), false);
    });

    m_debounce.setSingleShot(true);
    m_debounce.setInterval(110);
    connect(&m_debounce, &QTimer::timeout, this, [this] { Search::instance()->requestSuggestions(m_edit->text()); });
    connect(Search::instance(), &Search::suggestionsReady, this, [this](const QString& forText, const QStringList& s) {
        if (!isVisible() || forText != m_edit->text()) return;
        m_suggestions = s;
        refresh();
    });
    connect(m_edit, &QLineEdit::textEdited, this, [this] { m_suggestions.clear(); refresh(); m_debounce.start(); });
    m_scope = new TabToSearch(m_edit);
    connect(m_scope, &TabToSearch::scopeChanged, this, [this] { refresh(); });
}

void CommandPalette::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    Scrim::acquire(m_owner, this);     // slate backdrop over the main window while the palette is open
}
void CommandPalette::hideEvent(QHideEvent* e) {
    Scrim::release(this);
    QWidget::hideEvent(e);
}

void CommandPalette::open(const QString& initial) {
    if (m_scope) m_scope->clear();
    const QRect g = m_owner->window()->frameGeometry();
    m_edit->setText(initial);
    m_suggestions.clear();
    refresh();                                     // sizes the card to its rows
    move(g.center().x() - width() / 2, g.top() + std::max(40, g.height() / 7));
    show();
    raise();
    activateWindow();
    m_edit->setFocus();
    m_edit->selectAll();
}

void CommandPalette::refresh() {
    if (m_scope && m_scope->active()) {
        const QString q = m_edit->text().trimmed();
        QList<QuickEntry> one;
        if (!q.isEmpty()) one << QuickEntry{QuickEntry::Go, tr("Search %1 for \"%2\"").arg(m_scope->name(), q), {}, m_scope->url(q).toString(),
                                            Theme::instance()->glyph(Theme::Search, 16)};
        m_list->setEntries(one);
        fitToContent();
        return;
    }
    m_list->setEntries(buildQuickEntries(m_edit->text(), m_suggestions, m_tabs, true));
    fitToContent();
}

// The list is exactly as tall as its rows (+4px), capped at 420px with per-pixel scrolling, so the
// last row (e.g. "Zap Element") is never cut off by the card.
void CommandPalette::fitToContent() {
    const int rows = m_list->contentHeight();
    m_list->setVisible(rows > 0);
    const QRect g = m_owner->window()->frameGeometry();
    // Never taller than the screen below the palette's top edge: the last row is always reachable.
    int room = 420;
    if (QScreen* sc = m_owner->window()->screen())
        room = std::clamp(sc->availableGeometry().bottom() - (g.top() + std::max(40, g.height() / 7)) - 160, 120, 420);
    m_list->setFixedHeight(std::min(room, rows + 4));
    // Drop the cached size hints first: a stale hint from a longer list kept the palette tall while typing.
    if (QLayout* cl = m_card->layout()) { cl->invalidate(); cl->activate(); }
    if (auto* lay = layout()) { lay->invalidate(); lay->activate(); }
    const int w = std::min(560, g.width() - 80) + 48;
    // outer shadow margins 24+24, card padding 10+10, field 40, spacing 8
    int h = 48 + 20 + 40 + (rows > 0 ? 8 + m_list->height() : 0);
    if (auto* lay = layout()) h = std::max(h, lay->sizeHint().height());   // never smaller than what the layout needs
    setFixedSize(w, h);
}

void CommandPalette::paintEvent(QPaintEvent*) {
    QPainter p(this);
    FloatCard::paintCard(p, QRectF(m_card->geometry()), 14);
}

bool CommandPalette::eventFilter(QObject* o, QEvent* e) {
    if (o == m_edit && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        switch (k->key()) {
        case Qt::Key_Escape: hide(); return true;
        case Qt::Key_Down: m_list->step(1); return true;
        case Qt::Key_Up: m_list->step(-1); return true;
        case Qt::Key_Tab: m_list->step(1); return true;
        case Qt::Key_Return:
        case Qt::Key_Enter: {
            if (m_scope && m_scope->active()) {
                if (m_edit->text().trimmed().isEmpty()) return true;
                const QuickEntry se{QuickEntry::Go, m_edit->text().trimmed(), {}, m_scope->url(m_edit->text()).toString(), {}};
                m_scope->clear();
                hide();
                emit entryActivated(se, k->modifiers() & Qt::AltModifier);
                return true;
            }
            QuickEntry entry = m_list->entry(m_list->currentRow());
            if (entry.title.isEmpty()) {
                const auto r = Search::instance()->resolve(m_edit->text());
                entry = r.kind == Search::Resolved::Command ? QuickEntry{QuickEntry::Cmd, r.command, {}, {}, {}}
                                                            : QuickEntry{QuickEntry::Go, m_edit->text(), {}, r.url.toString(), {}};
            }
            if (entry.kind == QuickEntry::Cmd && m_edit->text().trimmed().startsWith('>'))
                entry.title = m_edit->text().trimmed().mid(1).trimmed();
            hide();
            emit entryActivated(entry, k->modifiers() & Qt::AltModifier);
            return true;
        }
        default: break;
        }
    }
    if (o == m_edit && e->type() == QEvent::FocusOut) {
        // Clicking outside closes the switcher (unless focus moved into the list).
        QTimer::singleShot(0, this, [this] { if (!isActiveWindow()) hide(); });
    }
    return QWidget::eventFilter(o, e);
}

} // namespace sb
