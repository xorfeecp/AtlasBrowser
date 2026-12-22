#include <QGuiApplication>
#include <QClipboard>
#include <QDir>
#include <QProcess>
#include "ui/Popovers.h"
#include "features/Extensions.h"
#include "ui/Controls.h"
#include "ui/Theme.h"
#include "core/WebView.h"
#include "features/SiteStore.h"
#include "features/CrxInstaller.h"
#include "storage/Database.h"
#include <QApplication>
#include <QDateTime>
#include <QPointer>
#include <QDesktopServices>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace sb {

static constexpr int kShadowPad = 14;   // transparent margin around the card for the painted soft shadow

// ---------------------------------------------------------------- FloatCard
static QList<QPointer<FloatCard>>& popovers() {
    static QList<QPointer<FloatCard>> list;
    return list;
}

static Qt::WindowFlags cardFlags(bool popover) {
    return (popover ? Qt::Popup : Qt::Tool) | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
}

// One top-level QFrame per card: translucent window, a single paintEvent draws the shadow, the 12px rounded
// #FFFFFF card and its 1px #E5E7EB hairline. No nested frames or QGraphicsEffects (they left ghost copies behind).
FloatCard::FloatCard(QWidget* owner, int cardWidth, bool popover)
    : QFrame(owner ? owner->window() : nullptr, cardFlags(popover)), m_cardWidth(cardWidth), m_popover(popover) {
    setAttribute(Qt::WA_TranslucentBackground);      // must be set before the native window is created / shown
    setAttribute(Qt::WA_NoSystemBackground);
    setFrameShape(QFrame::NoFrame);
    popovers() << this;
    m_body = new QVBoxLayout(this);
    m_body->setContentsMargins(kShadowPad + 14, kShadowPad + 12, kShadowPad + 14, kShadowPad + 12);
    m_body->setSpacing(8);
    setFixedWidth(cardWidth + 2 * kShadowPad);
}

QRectF FloatCard::cardRect() const { return QRectF(rect()).adjusted(kShadowPad, kShadowPad, -kShadowPad, -kShadowPad); }

void FloatCard::setCardMargins(int l, int t, int r, int b) {
    m_body->setContentsMargins(kShadowPad + l, kShadowPad + t, kShadowPad + r, kShadowPad + b);
}

namespace {
class CardBehind : public QObject {
public:
    CardBehind(QWidget* host, QWidget* card, qreal radius, QColor fill)
        : QObject(host), m_card(card), m_radius(radius), m_fill(fill) {}
    bool eventFilter(QObject* o, QEvent* e) override {
        if (e->type() == QEvent::Paint && m_card) {
            QPainter p(static_cast<QWidget*>(o));
            FloatCard::paintCard(p, QRectF(m_card->geometry()), m_radius, m_fill);
        }
        return false;
    }
private:
    QPointer<QWidget> m_card;
    qreal m_radius;
    QColor m_fill;
};
} // namespace

void FloatCard::paintCardBehind(QWidget* host, QWidget* card, qreal radius, const QColor& fill) {
    host->setAttribute(Qt::WA_TranslucentBackground);
    host->installEventFilter(new CardBehind(host, card, radius, fill));
}

void FloatCard::paintCard(QPainter& p, const QRectF& card, qreal radius, const QColor& fill) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    // Soft ambient shadow: a few widening, fading rounded rects (cheap, no offscreen blur pass).
    p.setPen(Qt::NoPen);
    auto* th = Theme::instance();
    if (th->metrics().shadows) {                     // Lean Mode: flat cards, no shadow passes
        for (int i = 1; i <= 8; ++i) {
            const qreal grow = i * 1.5;
            p.setBrush(QColor(15, 23, 42, (th->dark() ? 22 : 10) - i));
            p.drawRoundedRect(card.adjusted(-grow, -grow + 3, grow, grow + 3), radius + grow, radius + grow);
        }
    }
    p.setBrush(fill.isValid() ? fill : th->surface());
    p.setPen(QPen(th->dark() ? th->hairline().lighter(130) : th->hairline(), 1));
    p.drawRoundedRect(card.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p.restore();
}

void FloatCard::paintEvent(QPaintEvent*) {
    QPainter p(this);
    paintCard(p, cardRect(), 12);
}

void FloatCard::setPopover(bool on) {
    if (on == m_popover || isVisible()) return;
    m_popover = on;
    setWindowFlags(cardFlags(on));
    setAttribute(Qt::WA_TranslucentBackground);
}

bool FloatCard::justClosed() const { return m_hiddenAt && QDateTime::currentMSecsSinceEpoch() - m_hiddenAt < 250; }

void FloatCard::closeAllPopovers() {
    for (const auto& c : popovers()) if (c && c->isPopover() && c->isVisible()) c->hide();
}

void FloatCard::hideEvent(QHideEvent* e) {
    m_hiddenAt = QDateTime::currentMSecsSinceEpoch();
    QFrame::hideEvent(e);
}

void FloatCard::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { hide(); return; }
    QFrame::keyPressEvent(e);
}

// Height for the card's fixed width. adjustSize() asks each child for its single-line size hint, so a word-wrapped
// label got one line's height and its text was cut at the top and bottom (notifications showed this most). The
// layout's height-for-width is the real height; it is capped at `maxH` (the room on screen), never below the minimum.
void FloatCard::fitHeight(int maxH) {
    ensurePolished();                    // children too: measure in the fonts the style sheet gives them
    QLayout* l = layout();
    if (!l) { adjustSize(); return; }
    l->invalidate();
    l->activate();
    int h = l->hasHeightForWidth() ? l->totalHeightForWidth(width()) : l->totalSizeHint().height();
    h = std::max(h, l->totalMinimumSize().height());
    if (maxH > 0) h = std::min(h, maxH);
    resize(width(), h);
}

void FloatCard::showAt(const QPoint& p) {
    // Single instance: opening any card popover first closes every other one (and any open QMenu / Qt popup).
    if (m_popover) {
        for (const auto& c : popovers()) if (c && c != this && c->isPopover() && c->isVisible()) c->hide();
        while (QWidget* w = QApplication::activePopupWidget()) { if (w == this) break; w->close(); }
    }
    {
        int maxH = 0;
        if (QScreen* s = QGuiApplication::screenAt(p)) maxH = s->availableGeometry().height() - 16 + 2 * kShadowPad;
        fitHeight(maxH);
    }
    // The card sits kShadowPad inside the window; keep the *card* 8px away from the screen edges.
    QPoint pos(p.x() - kShadowPad, p.y() - kShadowPad);
    if (QScreen* s = QGuiApplication::screenAt(p)) {
        const QRect a = s->availableGeometry().adjusted(8 - kShadowPad, 8 - kShadowPad, kShadowPad - 8, kShadowPad - 8);
        pos.setX(std::clamp(pos.x(), a.left(), std::max(a.left(), a.right() - width())));
        pos.setY(std::clamp(pos.y(), a.top(), std::max(a.top(), a.bottom() - height())));
    }
    move(pos);
    show();
    raise();
}

void FloatCard::showAnchoredTopRight(const QRect& r, int margin) {
    showAt(QPoint(r.right() - m_cardWidth - margin, r.top() + margin));
}

// -------------------------------------------------------------- ZoomPopover
ZoomPopover::ZoomPopover(QWidget* owner) : FloatCard(owner, 248, true) {
    setCardMargins(8, 8, 8, 8);
    auto* th = Theme::instance();
    auto* row = new QHBoxLayout;
    row->setSpacing(2);
    auto icon = [this, th, row](Theme::Glyph g, const QString& name) {
        auto* b = new QToolButton(this);
        b->setObjectName("Chrome");
        b->setIcon(th->glyph(g, 16));
        b->setIconSize({16, 16});
        b->setFixedSize(30, 28);
        b->setFocusPolicy(Qt::NoFocus);
        b->setAccessibleName(name);
        row->addWidget(b);
        return b;
    };
    auto text = [this, th, row](const QString& t) {
        auto* b = new QToolButton(this);
        b->setObjectName("ZoomText");
        b->setText(t);
        b->setFont(th->uiFont(12, QFont::Medium));
        b->setCheckable(false);
        b->setFixedHeight(28);
        b->setFocusPolicy(Qt::NoFocus);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(QStringLiteral("QToolButton#ZoomText{background:transparent;color:#374151;border:none;border-radius:8px;padding:0 9px;}"
                         "QToolButton#ZoomText:hover{background:#F3F4F6;}")
                         + QString("QToolButton#ZoomText:checked{background:%1;color:%2;}").arg(Theme::instance()->accentSoft().name(), Theme::instance()->accent().name()));
        row->addWidget(b);
        return b;
    };
    auto* minus = icon(Theme::Minimize, tr("Zoom out"));
    m_value = new QLabel(this);
    m_value->setFont(th->uiFont(13, QFont::DemiBold));
    m_value->setAlignment(Qt::AlignCenter);
    m_value->setMinimumWidth(46);
    row->addWidget(m_value);
    auto* plus = icon(Theme::Add, tr("Zoom in"));
    auto* sep = new QFrame(this);
    sep->setFixedSize(1, 18);
    sep->setStyleSheet("background:#E5E7EB;");
    row->addSpacing(2);
    row->addWidget(sep);
    row->addSpacing(2);
    m_fit = text(tr("Fit"));
    m_fit->setCheckable(true);
    auto* resetBtn = text(tr("Reset"));
    body()->addLayout(row);
    m_note = new QLabel(this);
    m_note->setObjectName("Muted");
    m_note->setFont(th->uiFont(11));
    m_note->setContentsMargins(6, 0, 6, 2);
    m_note->setWordWrap(true);
    body()->addWidget(m_note);
    connect(minus, &QToolButton::clicked, this, [this] { emit step(-1); });
    connect(plus, &QToolButton::clicked, this, [this] { emit step(1); });
    connect(m_fit, &QToolButton::clicked, this, [this] { emit fit(); });
    connect(resetBtn, &QToolButton::clicked, this, [this] { emit reset(); });
}

void ZoomPopover::setZoom(double factor, bool autoFit) {
    m_value->setText(QString("%1%").arg(qRound(factor * 100)));
    m_fit->setChecked(autoFit);
    m_note->setText(autoFit ? tr("Fitted to the window width. Zooming by hand remembers it for this site.")
                            : tr("Remembered for this site."));
}

void ZoomPopover::openAt(const QRect& pill, double factor, bool autoFit, const QString& host) {
    Q_UNUSED(host);
    setZoom(factor, autoFit);
    adjustSize();
    showAt(QPoint(pill.right() - (width() - 2 * kShadowPad) + 8, pill.bottom() + 8));
}

// ----------------------------------------------------------------- FindPill
FindPill::FindPill(QWidget* owner) : FloatCard(owner, 320) {
    auto* row = new QHBoxLayout;
    row->setSpacing(6);
    setCardMargins(10, 8, 8, 8);
    auto* icon = new QLabel(this);
    icon->setPixmap(Theme::instance()->glyph(Theme::Search, 14, Theme::instance()->muted()).pixmap(14, 14));
    row->addWidget(icon);
    m_edit = new QLineEdit(this);
    m_edit->setPlaceholderText(tr("Find in page"));
    m_edit->setStyleSheet("QLineEdit{background:transparent;border:none;padding:2px 0;}"
                          "QLineEdit:focus{background:transparent;border:none;}");
    m_edit->installEventFilter(this);
    row->addWidget(m_edit, 1);
    m_count = new QLabel(this);
    m_count->setObjectName("Muted");
    row->addWidget(m_count);
    auto mk = [this, row](Theme::Glyph g, const QString& tip) {
        auto* b = new QToolButton(this);
        b->setObjectName("Chrome");
        b->setIcon(Theme::instance()->glyph(g, 14, Theme::instance()->text2()));
        b->setIconSize({14, 14});
        b->setFixedSize(24, 24);
        b->setToolTip(tip);
        row->addWidget(b);
        return b;
    };
    auto* up = mk(Theme::ChevronDown, tr("Previous (Shift+Enter)"));
    auto* down = mk(Theme::ChevronDown, tr("Next (Enter)"));
    {   // up arrow = rotated chevron
        QPixmap pm = Theme::instance()->glyph(Theme::ChevronDown, 14, Theme::instance()->text2()).pixmap(14, 14);
        up->setIcon(QIcon(pm.transformed(QTransform().rotate(180))));
    }
    auto* close = mk(Theme::Close, tr("Close (Esc)"));
    body()->addLayout(row);
    connect(up, &QToolButton::clicked, this, [this] { search(true, false); });
    connect(down, &QToolButton::clicked, this, [this] { search(false, false); });
    connect(close, &QToolButton::clicked, this, [this] { clearHighlights(); hide(); });
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(120);
    connect(&m_debounce, &QTimer::timeout, this, [this] { search(false, true); });
    connect(m_edit, &QLineEdit::textChanged, this, [this] { m_debounce.start(); });
}

void FindPill::openFor(WebView* view, const QRect& r) {
    m_view = view;
    showAnchoredTopRight(r);
    activateWindow();
    m_edit->setFocus();
    m_edit->selectAll();
}

static QString jsQuote(const QString& s) {
    QString o = "\"";
    for (QChar c : s) {
        if (c == '\\' || c == '"') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        o += c;
    }
    return o + "\"";
}

void FindPill::search(bool backwards, bool fresh) {
    if (!m_view) return;
    const QString q = m_edit->text();
    if (q.isEmpty()) { clearHighlights(); m_count->clear(); return; }
    // window.find() selects + scrolls to the match; the count comes from the visible text.
    const QString js = QString("(function(q,back,fresh){ var s=window.getSelection(); if(fresh) s.removeAllRanges();"
                               "var ok=window.find(q,false,back,true,false,false,false);"
                               "var t=(document.body?document.body.innerText:'');"
                               "var n=0,i=-1,lq=q.toLowerCase(),lt=t.toLowerCase();"
                               "while((i=lt.indexOf(lq,i+1))!==-1) n++;"
                               "return ok?n:0;})(%1,%2,%3)")
                           .arg(jsQuote(q), backwards ? "true" : "false", fresh ? "true" : "false");
    QPointer<FindPill> self(this);
    m_view->executeScript(js, [self](const QString& json) {
        if (!self) return;
        const int n = com::decodeScriptResult(json).toInt();
        self->m_count->setText(n > 0 ? tr("%n match(es)", nullptr, n) : tr("No results"));
    });
}

void FindPill::clearHighlights() {
    if (m_view) m_view->executeScript("window.getSelection().removeAllRanges();");
}

bool FindPill::eventFilter(QObject* o, QEvent* e) {
    if (o == m_edit && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_Escape) { clearHighlights(); hide(); if (m_view) m_view->focusPage(); return true; }
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) {
            search(k->modifiers() & Qt::ShiftModifier, false);
            return true;
        }
    }
    return FloatCard::eventFilter(o, e);
}

void FindPill::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { hide(); return; }
    FloatCard::keyPressEvent(e);
}

// ----------------------------------------------------------- BoostsPopover
static QWidget* toggleRow(const QString& text, ToggleSwitch* sw, QWidget* parent) {
    auto* w = new QWidget(parent);
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(0, 2, 0, 2);
    auto* label = new QLabel(text, w);
    label->setFont(Theme::instance()->uiFont(13, QFont::Medium));
    l->addWidget(label, 1);
    l->addWidget(sw);
    return w;
}

BoostsPopover::BoostsPopover(QWidget* owner) : FloatCard(owner, 280, true) {
    m_title = new QLabel(this);
    m_title->setFont(Theme::instance()->headerFont(13, QFont::DemiBold));
    body()->addWidget(m_title);
    m_host_label = new QLabel(this);
    m_host_label->setFont(Theme::instance()->uiFont(11));
    m_host_label->setStyleSheet("color:#6B7280");
    body()->addWidget(m_host_label);

    m_hide = new ToggleSwitch(this);
    m_font = new ToggleSwitch(this);
    m_theme = new ToggleSwitch(this);
    m_css = new ToggleSwitch(this);
    body()->addWidget(toggleRow(tr("Hide Shorts & Distractions"), m_hide, this));
    body()->addWidget(toggleRow(tr("Custom Clean Font"), m_font, this));
    body()->addWidget(toggleRow(tr("Darken pages that stay light"), m_theme, this));
    body()->addWidget(toggleRow(tr("Custom CSS"), m_css, this));
    m_shield = new ToggleSwitch(this);
    body()->addWidget(toggleRow(tr("Ad & Tracker Shield"), m_shield, this));
    m_blocked = new QLabel(this);
    m_blocked->setFont(Theme::instance()->uiFont(11));
    m_blocked->setStyleSheet("color:#6B7280");
    body()->addWidget(m_blocked);
    connect(m_shield, &QAbstractButton::toggled, this, [this](bool on) {
        if (m_loading || m_host.isEmpty()) return;
        m_blockedCount = 0;                        // the page reloads with the new setting
        setBlockedCount(0);
        emit shieldToggled(m_host, on);
    });

    m_cssEdit = new QPlainTextEdit(this);
    m_cssEdit->setPlaceholderText(tr("/* CSS for this site, applied live */\nbody { font-size: 17px; }"));
    m_cssEdit->setFont(QFont("Cascadia Code", 10));
    m_cssEdit->setFixedHeight(96);
    m_cssEdit->setVisible(false);
    body()->addWidget(m_cssEdit);

    auto* zap = new QPushButton(tr("Zap Element    Ctrl+Shift+H"), this);
    zap->setObjectName("BoostZap");
    zap->setMinimumHeight(36);
    zap->setToolTip(tr("Click any element on the page to hide it permanently on this site"));
    body()->addWidget(zap);
    auto* manage = new QPushButton(tr("Manage Boosts"), this);
    manage->setFlat(true);
    auto* reset = new QPushButton(tr("Reset Site to Default"), this);
    reset->setFlat(true);
    reset->setToolTip(tr("Remove this site's presets, custom CSS and hidden elements"));
    body()->addWidget(manage);
    body()->addWidget(reset);

    m_save.setSingleShot(true);
    m_save.setInterval(300);
    connect(&m_save, &QTimer::timeout, this, [this] {
        if (!m_host.isEmpty()) SiteStore::instance()->setCss(m_host, m_css->isChecked() ? m_cssEdit->toPlainText() : QString());
    });
    connect(m_cssEdit, &QPlainTextEdit::textChanged, this, [this] { if (!m_loading) m_save.start(); });
    connect(m_css, &QAbstractButton::toggled, this, [this](bool on) {
        m_cssEdit->setVisible(on);
        adjustSize();
        if (m_loading || m_host.isEmpty()) return;
        const QString key = "boost.css." + m_host;
        if (on) {                                  // restore what was stashed when it was switched off
            m_loading = true;
            m_cssEdit->setPlainText(Database::setting(key).toString());
            m_loading = false;
            m_save.start();
        } else {
            Database::setSetting(key, m_cssEdit->toPlainText());
            SiteStore::instance()->setCss(m_host, QString());
        }
    });
    for (auto* t : {m_hide, m_font, m_theme}) connect(t, &QAbstractButton::toggled, this, [this] { applyFlags(); });
    connect(zap, &QPushButton::clicked, this, [this] { hide(); emit zapRequested(); });
    connect(manage, &QPushButton::clicked, this, [this] { hide(); emit manageRequested(); });
    connect(reset, &QPushButton::clicked, this, [this] {
        if (m_host.isEmpty()) return;
        SiteStore::instance()->resetSite(m_host);
        m_loading = true;
        m_cssEdit->clear();
        m_css->setChecked(false);
        m_hide->setChecked(false); m_font->setChecked(false); m_theme->setChecked(false);
        m_loading = false;
        hide();
    });
}

void BoostsPopover::applyFlags() {
    if (m_loading || m_host.isEmpty()) return;
    int f = 0;
    if (m_hide->isChecked()) f |= SiteStore::HideDistractions;
    if (m_font->isChecked()) f |= SiteStore::CleanFont;
    if (m_theme->isChecked()) f |= SiteStore::ForceDark;
    SiteStore::instance()->setBoosts(m_host, f);
}

void BoostsPopover::openFor(const QString& host, bool readerOn, const QPoint& anchor, int blockedCount, bool shieldOn) {
    m_host = host;
    m_loading = true;
    Q_UNUSED(readerOn);
    m_title->setText(tr("Site Boosts"));
    m_host_label->setText(host.isEmpty() ? tr("this page") : host);
    const int bf = SiteStore::instance()->boosts(host);
    m_hide->setChecked(bf & SiteStore::HideDistractions);
    m_font->setChecked(bf & SiteStore::CleanFont);
    m_theme->setChecked(bf & SiteStore::ForceDark);
    const QString css = SiteStore::instance()->css(host);
    m_css->setChecked(!css.isEmpty());
    m_cssEdit->setPlainText(css);
    m_cssEdit->setVisible(!css.isEmpty());
    m_shield->setChecked(shieldOn);
    m_loading = false;
    setBlockedCount(blockedCount);
    showAt(anchor + QPoint(0, 6));
    activateWindow();
}

void BoostsPopover::setBlockedCount(int count) {
    m_blockedCount = count;
    m_blocked->setText(m_shield->isChecked() ? tr("%n ad(s) & tracker(s) blocked on this page", nullptr, count)
                                             : tr("Shield is off for this site"));
}

// ---------------------------------------------------------- DownloadsPill
static QString humanSize(qint64 b) {
    if (b < 0) return QObject::tr("…");
    const double mb = b / 1048576.0;
    if (mb >= 1024) return QString::number(mb / 1024.0, 'f', 1) + " GB";
    if (mb >= 1) return QString::number(mb, 'f', mb < 10 ? 1 : 0) + " MB";
    return QString::number(std::max<qint64>(1, b / 1024)) + " KB";
}

DownloadsPill::DownloadsPill(QWidget* owner) : FloatCard(owner, 320) {
    m_title = new QLabel(tr("Downloads"), this);
    m_title->setFont(Theme::instance()->headerFont(13, QFont::DemiBold));
    body()->addWidget(m_title);
    m_none = new QLabel(tr("Nothing downloaded in this session yet."), this);
    m_none->setObjectName("Muted");
    m_none->setFont(Theme::instance()->uiFont(12));
    body()->addWidget(m_none);
    m_hideTimer.setSingleShot(true);
    m_hideTimer.setInterval(6000);
    connect(&m_hideTimer, &QTimer::timeout, this, [this] { hide(); });
}

void DownloadsPill::openList(const QPoint& anchor) {
    m_hideTimer.stop();
    if (isVisible()) hide();
    setPopover(true);                    // from the header button it behaves like every other popover
    m_none->setVisible(m_rows.isEmpty());
    adjustSize();
    showAt(QPoint(anchor.x() - (width() - 2 * kShadowPad) + 12, anchor.y() + 6));
    activateWindow();
}

void DownloadsPill::started(const QString& id, const QString& name, qint64 total, const QRect& r, const QString& src) {
    if (isVisible() && isPopover()) hide();
    setPopover(false);                   // auto-shown while downloading: never grabs the mouse
    m_none->hide();
    auto* th = Theme::instance();
    auto* box = new QWidget(this);
    auto* l = new QVBoxLayout(box);
    l->setContentsMargins(0, 2, 0, 2);
    l->setSpacing(4);
    auto* top = new QHBoxLayout;
    auto* n = new QLabel(QFontMetrics(th->uiFont(13)).elidedText(name, Qt::ElideMiddle, 190), box);
    n->setFont(th->uiFont(13, QFont::Medium));
    n->setToolTip(name);
    auto* sub = new QLabel(humanSize(0) + " / " + humanSize(total), box);
    sub->setObjectName("Muted");
    top->addWidget(n, 1);
    top->addWidget(sub);
    l->addLayout(top);
    auto* bar = new QProgressBar(box);
    bar->setTextVisible(false);
    bar->setRange(0, 1000);
    l->addWidget(bar);
    // Open · Show in Folder · Copy Link (Open / Show in Folder light up once the file is complete)
    auto* actions = new QWidget(box);
    auto* al = new QHBoxLayout(actions);
    al->setContentsMargins(0, 0, 0, 0);
    al->setSpacing(4);
    auto link = [&](const QString& text, const QString& role) {
        auto* b = new QPushButton(text, actions);
        b->setFlat(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFont(th->uiFont(12, QFont::Medium));
        b->setProperty("dlRole", role);
        b->setStyleSheet(QString("QPushButton{background:transparent;border:none;border-radius:6px;padding:3px 8px;color:%1;}"
                                 "QPushButton:hover{background:%2;}QPushButton:disabled{color:%3;}")
                             .arg(th->accent().name(), th->fill().name(QColor::HexArgb), th->muted().name()));
        al->addWidget(b);
        return b;
    };
    auto* open = link(tr("Open"), "open");
    auto* folder = link(tr("Show in Folder"), "folder");
    auto* copy = link(tr("Copy Link"), "copy");
    auto* cancel = link(tr("Cancel"), "cancel");
    al->addStretch(1);
    connect(cancel, &QPushButton::clicked, this, [this, id, cancel] {
        if (WebView::cancelDownload(id)) { cancel->setEnabled(false); cancel->setText(tr("Cancelling…")); }
    });
    open->setEnabled(false);
    folder->setEnabled(false);
    copy->setEnabled(!src.isEmpty() && !src.startsWith("data:") && !src.startsWith("blob:"));
    connect(open, &QPushButton::clicked, this, [this, id] {
        const QString path = m_rows.value(id).path;
        if (!path.isEmpty()) QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        if (isPopover()) hide();
    });
    connect(folder, &QPushButton::clicked, this, [this, id] {
        const QString path = m_rows.value(id).path;
        if (path.isEmpty()) return;
        // Explorer with the file selected
        QProcess::startDetached("explorer.exe", {"/select,", QDir::toNativeSeparators(path)});
        if (isPopover()) hide();
    });
    connect(copy, &QPushButton::clicked, this, [this, id, copy] {
        QGuiApplication::clipboard()->setText(m_rows.value(id).url);
        copy->setText(tr("Copied"));
        QTimer::singleShot(1400, copy, [copy] { copy->setText(QObject::tr("Copy Link")); });
    });
    l->addWidget(actions);
    body()->addWidget(box);
    Row row;
    row.box = box; row.sub = sub; row.bar = bar; row.actions = actions; row.name = name; row.url = src; row.total = total;
    m_rows.insert(id, row);
    m_hideTimer.stop();
    showAnchoredTopRight(r);
    emitActivity();
}

void DownloadsPill::progress(const QString& id, qint64 got, qint64 total) {
    auto it = m_rows.find(id);
    if (it == m_rows.end()) return;
    it->got = got;
    it->total = total;
    it->sub->setText(humanSize(got) + " / " + humanSize(total));
    it->bar->setValue(total > 0 ? int(1000.0 * got / total) : 0);
    emitActivity();
}

void DownloadsPill::finished(const QString& id, bool ok, const QString& path) {
    auto it = m_rows.find(id);
    if (it == m_rows.end()) return;
    it->path = path;
    it->done = true;
    it->bar->setValue(ok ? 1000 : 0);
    it->bar->setVisible(!ok);
    it->sub->setText(ok ? humanSize(it->total > 0 ? it->total : it->got) : tr("Cancelled or failed"));
    for (auto* b : it->actions->findChildren<QPushButton*>()) {
        const QString role = b->property("dlRole").toString();
        if (role == "open" || role == "folder") b->setEnabled(ok && !path.isEmpty());
        if (role == "cancel") b->hide();
    }
    m_hideTimer.start();
    emitActivity();
}

void DownloadsPill::emitActivity() {
    qint64 got = 0, total = 0;
    int active = 0;
    bool unknown = false;
    for (const auto& r : std::as_const(m_rows)) {
        if (r.done) continue;
        ++active;
        if (r.total <= 0) unknown = true;
        got += r.got;
        total += std::max<qint64>(0, r.total);
    }
    emit activityChanged(active > 0, unknown || total <= 0 ? -1.0 : double(got) / double(total));
}

void DownloadsPill::enterEvent(QEnterEvent*) { m_hideTimer.stop(); }
void DownloadsPill::leaveEvent(QEvent*) { if (!isPopover()) m_hideTimer.start(); }

} // namespace sb


namespace sb {

ExtensionsPopover::ExtensionsPopover(QWidget* owner) : FloatCard(owner, 320, true) {
    auto* th = Theme::instance();
    auto* head = new QHBoxLayout;
    auto* title = new QLabel(tr("Extensions"), this);
    title->setFont(th->headerFont(14, QFont::DemiBold));
    head->addWidget(title, 1);
    auto* gear = new QToolButton(this);
    gear->setObjectName("Chrome");
    gear->setIcon(th->glyph(Theme::Settings, 14));
    gear->setFixedSize(26, 26);
    gear->setToolTip(tr("Settings › Extensions"));
    connect(gear, &QToolButton::clicked, this, [this] { hide(); emit loadUnpacked(); });
    head->addWidget(gear);
    body()->addLayout(head);

    m_list = new QWidget(this);
    auto* ll = new QVBoxLayout(m_list);
    ll->setContentsMargins(0, 4, 0, 4);
    ll->setSpacing(2);
    body()->addWidget(m_list);
    m_empty = new QLabel(this);
    m_empty->setWordWrap(true);
    m_empty->setFont(th->uiFont(12));
    m_empty->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    body()->addWidget(m_empty);

    auto* line = new QFrame(this);
    line->setFixedHeight(1);
    line->setStyleSheet(QString("background:%1;").arg(th->hairline().name(QColor::HexArgb)));
    body()->addWidget(line);
    auto* load = new QPushButton(th->glyph(Theme::Add, 14, th->accent()), tr("  Load Unpacked Extension…"), this);
    load->setObjectName("Flat");
    load->setStyleSheet(QString("color:%1;").arg(th->accent().name()));
    connect(load, &QPushButton::clicked, this, [this] { hide(); emit loadUnpacked(); });
    body()->addWidget(load);
    auto* install = new QPushButton(th->glyph(Theme::Download, 14, th->accent()), tr("  Install from Chrome Web Store…"), this);
    install->setObjectName("Flat");
    install->setStyleSheet(QString("color:%1;").arg(th->accent().name()));
    install->setToolTip(tr("Paste a Chrome Web Store link (or open the extension's store page first). "
                           "Downloaded .crx files are installed automatically too."));
    connect(install, &QPushButton::clicked, this, [this] { hide(); emit installFromStore(); });
    body()->addWidget(install);
    auto* store = new QPushButton(tr("Browse the Chrome Web Store"), this);
    store->setObjectName("Flat");
    connect(store, &QPushButton::clicked, this, [this] { hide(); emit openUrl(QUrl("https://chromewebstore.google.com/category/extensions")); });
    body()->addWidget(store);
}

void ExtensionsPopover::openFor(WebView* view, const QPoint& anchorTopRight) {
    m_view = view;
    m_profile = view ? view->profileId() : QString();
    m_anchor = anchorTopRight;
    reload();
}

void ExtensionsPopover::openForProfile(const QString& profileId, const QPoint& anchorTopRight) {
    m_view = nullptr;
    m_profile = profileId;
    m_anchor = anchorTopRight;
    reload();
}

void ExtensionsPopover::reload() {
    auto* th = Theme::instance();
    auto* ll = static_cast<QVBoxLayout*>(m_list->layout());
    while (auto* it = ll->takeAt(0)) { if (auto* w = it->widget()) { w->hide(); w->deleteLater(); } delete it; }
    auto place = [this] {
        adjustSize();
        showAt(QPoint(m_anchor.x() - width() + 24, m_anchor.y() + 6));
        raise();
        activateWindow();
    };
    if (!m_view && m_profile.isEmpty()) {
        m_empty->setText(tr("Open a page first: extensions belong to the profile of the current tab."));
        m_empty->show();
        place();
        return;
    }
    m_empty->setText(tr("Loading…"));
    m_empty->show();
    place();
    QPointer<ExtensionsPopover> self = this;
    auto fill = [self, th, ll, place](bool ok, QList<WebView::ExtensionInfo> list) {
        if (!self) return;
        if (!ok) self->m_empty->setText(tr("This WebView2 runtime doesn't support extensions. Update Microsoft Edge WebView2."));
        else if (list.isEmpty()) self->m_empty->setText(tr("No extensions in this profile yet."));
        else self->m_empty->hide();
        for (const auto& e : list) {
            auto* row = new QWidget(self->m_list);
            row->setFixedHeight(38);
            auto* rl = new QHBoxLayout(row);
            rl->setContentsMargins(4, 0, 0, 0);
            rl->setSpacing(10);
            const QString dir = CrxInstaller::folderForId(e.id);
            const QIcon real = dir.isEmpty() ? QIcon() : CrxInstaller::manifestIcon(dir);
            auto* ic = new QLabel(row);
            ic->setPixmap((real.isNull() ? Theme::instance()->glyph(Theme::Puzzle, 20, Theme::instance()->text2()) : real).pixmap(20, 20));
            rl->addWidget(ic);
            auto* name = new QLabel(e.name, row);
            name->setFont(th->uiFont(13, QFont::Medium));
            name->setToolTip(e.id);
            rl->addWidget(name, 1);
            const QString popup = dir.isEmpty() ? QString() : CrxInstaller::manifestPopup(dir);
            if (!popup.isEmpty()) {         // the toolbar popup, opened in a small peek window of this profile
                auto* launch = new QToolButton(row);
                launch->setObjectName("Chrome");
                launch->setIcon(th->glyph(Theme::ExternalLink, 14));
                launch->setFixedSize(24, 24);
                launch->setAccessibleName(tr("Open %1").arg(e.name));
                launch->setEnabled(e.enabled);
                const QUrl url(QString("chrome-extension://%1/%2").arg(e.id, popup.startsWith('/') ? popup.mid(1) : popup));
                QObject::connect(launch, &QToolButton::clicked, self, [self, url] { if (self) { self->hide(); emit self->openPopup(url); } });
                rl->addWidget(launch);
            }
            auto* sw = new ToggleSwitch(row);
            sw->setChecked(e.enabled);
            sw->setToolTip(tr("Enable / disable"));
            rl->addWidget(sw);
            auto* rm = new QToolButton(row);
            rm->setObjectName("Chrome");
            rm->setIcon(th->glyph(Theme::Close, 12));
            rm->setFixedSize(24, 24);
            rm->setToolTip(tr("Remove from this profile"));
            rl->addWidget(rm);
            const QString id = e.id;
            QObject::connect(sw, &QAbstractButton::toggled, self, [self, id](bool on) {
                if (self && !self->m_profile.isEmpty()) Extensions::instance()->setEnabled(self->m_profile, id, on);
            });
            QObject::connect(rm, &QToolButton::clicked, self, [self, id] {
                if (self && !self->m_profile.isEmpty())
                    Extensions::instance()->remove(self->m_profile, id, [self](bool) { if (self) self->reload(); });
            });
            ll->addWidget(row);
        }
        place();
    };
    if (m_view) { m_view->listExtensions(fill); return; }
    Extensions::instance()->list(m_profile, [fill](bool ok, const QList<Extensions::Info>& infos) {
        QList<WebView::ExtensionInfo> list;
        for (const auto& i : infos) { WebView::ExtensionInfo e; e.id = i.id; e.name = i.name; e.enabled = i.enabled; list << e; }
        fill(ok, list);
    });
}

} // namespace sb
