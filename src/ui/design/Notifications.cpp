#include "ui/design/Notifications.h"
#include "ui/Theme.h"
#include <QEvent>
#include <algorithm>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

namespace sb {

static Theme::Glyph glyphFor(Notice::Kind k) {
    switch (k) {
    case Notice::Performance: return Theme::Leaf;
    case Notice::Update: return Theme::Download;
    case Notice::Success: return Theme::Check;
    case Notice::Warning: return Theme::Shield;
    case Notice::Restart: return Theme::Refresh;
    default: return Theme::Sparkle;
    }
}

static QColor tintFor(Notice::Kind k) {
    auto* th = Theme::instance();
    switch (k) {
    case Notice::Performance:
    case Notice::Success: return th->palette().success;
    case Notice::Warning: return th->palette().warning;
    default: return th->accent();
    }
}

NoticeCard::NoticeCard(QWidget* owner, const Notice& n) : FloatCard(owner, 340, false), m_id(n.id), m_kind(n.kind) {
    setAttribute(Qt::WA_ShowWithoutActivating);
    setCardMargins(16, 14, 12, 14);
    auto* row = new QHBoxLayout;
    row->setSpacing(12);
    auto* icon = new QLabel(this);
    icon->setFixedSize(32, 32);
    const QColor tint = tintFor(n.kind);
    QPixmap pm(64, 64);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        QColor bg = tint;
        bg.setAlpha(Theme::instance()->dark() ? 60 : 34);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawEllipse(QRectF(0, 0, 32, 32));
        Theme::drawGlyph(p, glyphFor(n.kind), QRectF(8, 8, 16, 16), tint);
    }
    icon->setPixmap(pm);
    row->addWidget(icon, 0, Qt::AlignTop);
    auto* col = new QVBoxLayout;
    col->setSpacing(3);
    auto* title = new QLabel(n.title, this);
    title->setFont(Theme::instance()->uiFont(14, QFont::DemiBold));
    title->setWordWrap(true);
    col->addWidget(title);
    if (!n.text.isEmpty()) {
        auto* text = new QLabel(n.text, this);
        text->setObjectName("Sub");
        text->setWordWrap(true);
        col->addWidget(text);
    }
    if (!n.actions.isEmpty()) {
        auto* btns = new QHBoxLayout;
        m_btns = btns;
        btns->setSpacing(8);
        btns->setContentsMargins(0, 8, 0, 0);
        for (const Notice::Action& a : n.actions) {
            auto* b = new QPushButton(a.label, this);
            b->setObjectName(a.primary ? "Primary" : "Secondary");
            b->setCursor(Qt::PointingHandCursor);
            auto run = a.run;
            connect(b, &QPushButton::clicked, this, [this, run] {
                closeAnimated();
                if (run) run();
            });
            btns->addWidget(b);
        }
        btns->addStretch(1);
        col->addLayout(btns);
    }
    row->addLayout(col, 1);
    auto* x = new QToolButton(this);
    x->setObjectName("Chrome");
    x->setIcon(Theme::instance()->glyph(Theme::Close, 14));
    x->setFixedSize(24, 24);
    x->setToolTip(tr("Close"));
    auto onClose = n.onClose;
    connect(x, &QToolButton::clicked, this, [this, onClose] {
        closeAnimated();
        if (onClose) onClose();
    });
    row->addWidget(x, 0, Qt::AlignTop);
    body()->addLayout(row);
    if (n.timeoutMs > 0) {
        m_timer.setSingleShot(true);
        m_timer.setInterval(n.timeoutMs);
        connect(&m_timer, &QTimer::timeout, this, &NoticeCard::closeAnimated);
        m_timer.start();
    }
    adjustSize();
}

void NoticeCard::paintEvent(QPaintEvent* e) {
    QPainter p(this);
    paintCard(p, cardRect(), Theme::instance()->metrics().radiusLg);
    Q_UNUSED(e);
}

bool NoticeCard::event(QEvent* e) {
    const bool r = FloatCard::event(e);
    switch (e->type()) {
    case QEvent::LayoutRequest: case QEvent::FontChange: case QEvent::StyleChange: case QEvent::ScreenChangeInternal:
    case QEvent::Polish:
        emit needsLayout();
        break;
    default: break;
    }
    return r;
}

QString NoticeCard::clipReport() const {
    const QRect inner = cardRect().toRect().adjusted(2, 2, -2, -2);
    QStringList bad;
    QList<QRect> rects;
    for (QWidget* w : findChildren<QWidget*>()) {
        if (!w->isVisible() || (!qobject_cast<QLabel*>(w) && !qobject_cast<QAbstractButton*>(w))) continue;
        const QRect g(w->mapTo(this, QPoint(0, 0)), w->size());
        QString name = qobject_cast<QLabel*>(w) ? static_cast<QLabel*>(w)->text().left(24) : static_cast<QAbstractButton*>(w)->text();
        if (name.isEmpty()) name = w->metaObject()->className();
        if (!inner.contains(g)) bad << QStringLiteral("'%1' outside the card").arg(name);
        if (auto* b = qobject_cast<QAbstractButton*>(w); b && !b->text().isEmpty() && b->width() + 1 < b->sizeHint().width())
            bad << QStringLiteral("'%1' label cut: needs %2 px, has %3").arg(name).arg(b->sizeHint().width()).arg(b->width());
        if (auto* l = qobject_cast<QLabel*>(w); l && l->wordWrap() && l->heightForWidth(l->width()) > l->height() + 1)
            bad << QStringLiteral("'%1' needs %2 px, has %3").arg(name).arg(l->heightForWidth(l->width())).arg(l->height());
        for (const QRect& o : rects) if (o.intersects(g)) { bad << QStringLiteral("'%1' overlaps another item").arg(name); break; }
        rects << g;
    }
    return bad.join("; ");
}

int NoticeCard::widthFor(int preferred, int maxW) {
    ensurePolished();
    if (m_btns) m_btns->setDirection(QBoxLayout::LeftToRight);
    layout()->invalidate();
    int need = layout()->minimumSize().width();
    if (need > maxW && m_btns) {
        m_btns->setDirection(QBoxLayout::TopToBottom);
        layout()->invalidate();
        need = layout()->minimumSize().width();
    }
    return std::max(preferred, need);
}

void NoticeCard::closeAnimated() {
    const int ms = Theme::instance()->motion(140);
    if (ms <= 0) { hide(); emit closed(); deleteLater(); return; }
    auto* a = new QPropertyAnimation(this, "windowOpacity", this);
    a->setDuration(ms);
    a->setStartValue(windowOpacity());
    a->setEndValue(0.0);
    connect(a, &QPropertyAnimation::finished, this, [this] { hide(); emit closed(); deleteLater(); });
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

// ----------------------------------------------------------------------------------- center
NotificationCenter::NotificationCenter(QWidget* window) : QObject(window), m_window(window) {
    window->installEventFilter(this);
}

bool NotificationCenter::eventFilter(QObject* o, QEvent* e) {
    switch (e->type()) {
    case QEvent::Move: case QEvent::Resize: case QEvent::WindowStateChange: case QEvent::Show: case QEvent::Hide:
        QTimer::singleShot(0, this, &NotificationCenter::relayout);
        break;
    default: break;
    }
    return QObject::eventFilter(o, e);
}

void NotificationCenter::post(const Notice& n) {
    if (!n.id.isEmpty()) dismiss(n.id);
    auto* card = new NoticeCard(m_window, n);
    m_cards.prepend(card);
    connect(card, &NoticeCard::closed, this, [this] { QTimer::singleShot(0, this, &NotificationCenter::relayout); });
    connect(card, &NoticeCard::needsLayout, this, &NotificationCenter::queueRelayout);
    // Measure with the fonts and style sheet it will really have: an unpolished label measures in the default font,
    // the card came out short, and the body text was cut by the title and the buttons.
    card->ensurePolished();
    relayout();
    const int ms = Theme::instance()->motion(180);
    card->setWindowOpacity(ms > 0 ? 0.0 : 1.0);
    card->show();
    queueRelayout();                // once more after the first show (the screen's real scale is known then)
    if (ms > 0) {
        auto* a = new QPropertyAnimation(card, "windowOpacity", card);
        a->setDuration(ms);
        a->setStartValue(0.0);
        a->setEndValue(1.0);
        a->setEasingCurve(QEasingCurve::OutCubic);
        a->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

void NotificationCenter::dismiss(const QString& id) {
    for (auto& c : m_cards) if (c && c->id() == id) { c->hide(); c->deleteLater(); }
    m_cards.removeIf([](const QPointer<NoticeCard>& c) { return !c || c->isHidden(); });
    relayout();
}

bool NotificationCenter::isShowing(const QString& id) const {
    for (const auto& c : m_cards) if (c && c->isVisible() && c->id() == id) return true;
    return false;
}

QList<NoticeCard*> NotificationCenter::visibleCards() const {
    QList<NoticeCard*> out;
    for (const auto& c : m_cards) if (c && c->isVisible()) out << c.data();
    return out;
}

void NotificationCenter::queueRelayout() {
    if (m_relayoutQueued) return;
    m_relayoutQueued = true;
    QTimer::singleShot(0, this, [this] { m_relayoutQueued = false; relayout(); });
}

void NotificationCenter::relayout() {
    m_cards.removeIf([](const QPointer<NoticeCard>& c) { return !c; });
    // Stacked from the top-right of the page area, each card measured for its width (wrapped text included). A card
    // that would run past the bottom of the page area waits hidden until one above it closes, so none is cut off.
    const QRect area = anchorRect ? anchorRect() : m_window->geometry();
    const int pad = FloatCard::kShadow;
    int y = area.top() + 10 - pad;
    for (const auto& c : m_cards) {
        if (!c) continue;
        // 340 px wide where there is room; a narrow window gets a narrower card (never past the page's edges), and
        // the height follows the wrapped text either way.
        const int cardW = std::clamp(area.width() - 20, 200, 340);
        const int w = c->widthFor(cardW + 2 * pad, area.width() - 20 + 2 * pad);   // never narrower than its labels
        if (c->width() != w) c->setFixedWidth(w);
        c->fitHeight(area.height() - 20 + 2 * pad);
        const QPoint tl(area.right() - c->width() - 10 + pad, y);
        c->move(tl);
        const bool fits = y + c->height() - pad <= area.bottom() - 10 || c == m_cards.first();
        y += c->height() - 2 * pad + 8;
        if (m_window->isMinimized() || !m_window->isVisible() || !fits) c->hide(); else if (!c->isVisible()) c->show();
    }
}

} // namespace sb
