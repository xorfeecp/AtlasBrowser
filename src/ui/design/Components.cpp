#include "ui/design/Components.h"
#include "ui/Controls.h"
#include "ui/Popovers.h"
#include <QApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

namespace sb {
namespace ui {

QLabel* heading(const QString& text, int level, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setObjectName(level <= 1 ? "H1" : level == 2 ? "H2" : "H3");
    const int px = level <= 1 ? 28 : level == 2 ? 22 : 18;
    l->setFont(Theme::instance()->headerFont(px, level <= 1 ? QFont::Bold : QFont::DemiBold));
    l->setWordWrap(true);
    return l;
}

QLabel* body(const QString& text, QWidget* parent, bool secondary) {
    auto* l = new QLabel(text, parent);
    l->setObjectName(secondary ? "Sub" : "Body");
    l->setFont(Theme::instance()->uiFont(secondary ? 13 : 14));
    l->setWordWrap(true);
    return l;
}

QLabel* caption(const QString& text, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setObjectName("Caption");
    l->setFont(Theme::instance()->uiFont(12));
    l->setWordWrap(true);
    return l;
}

static QPushButton* button(const QString& text, const char* name, QWidget* parent) {
    auto* b = new QPushButton(text, parent);
    b->setObjectName(name);
    b->setCursor(Qt::PointingHandCursor);
    b->setFont(Theme::instance()->uiFont(13, QString(name) == "Primary" ? QFont::DemiBold : QFont::Medium));
    b->setMinimumHeight(Theme::instance()->metrics().controlH);
    return b;
}
QPushButton* primary(const QString& text, QWidget* parent) { return button(text, "Primary", parent); }
QPushButton* secondary(const QString& text, QWidget* parent) { return button(text, "Secondary", parent); }
QPushButton* ghost(const QString& text, QWidget* parent) { return button(text, "Ghost", parent); }

QFrame* card(QWidget* parent, bool soft) {
    auto* f = new QFrame(parent);
    f->setObjectName(soft ? "RdCardSoft" : "RdCard");
    f->setAttribute(Qt::WA_StyledBackground);
    return f;
}

QPixmap glyphBadge(Theme::Glyph g, int px, const QColor& tint, bool filled) {
    QPixmap pm(px * 2, px * 2);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    if (filled) {
        QColor bg = tint;
        bg.setAlpha(Theme::instance()->dark() ? 56 : 30);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(QRectF(0, 0, px, px), px * 0.28, px * 0.28);
    }
    const qreal pad = filled ? px * 0.25 : 0;
    Theme::drawGlyph(p, g, QRectF(pad, pad, px - 2 * pad, px - 2 * pad), tint);
    return pm;
}

QWidget* hline(QWidget* parent) {
    auto* f = new QFrame(parent);
    f->setFixedHeight(1);
    f->setStyleSheet(QString("background:%1;").arg(Theme::instance()->hairline().name(QColor::HexArgb)));
    return f;
}

} // namespace ui

// ======================================================================= OptionCard
OptionCard::OptionCard(QWidget* parent) : QAbstractButton(parent) {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_Hover);
}

QSize OptionCard::sizeHint() const {
    if (m_radio) {
        const int lines = m_sub.isEmpty() ? 1 : 1 + int(m_sub.size() / 60) + 1;
        return {320, 28 + lines * 17};
    }
    int h = 18;
    if (m_preview) h += 92;
    if (m_glyph >= 0) h += 42;
    h += 26;                                   // title
    if (!m_sub.isEmpty()) h += 20 + int(m_sub.size() / 34) * 16;
    h += int(m_bullets.size()) * 21;
    if (!m_footer.isEmpty()) h += 26;
    return {220, h + 14};
}

void OptionCard::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    const auto& pal = th->palette();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
    const qreal rad = th->metrics().radiusLg;
    const bool on = isChecked();
    p.setPen(QPen(on ? pal.accent : (m_hover ? pal.text2 : pal.hairline), on ? 2 : 1));
    p.setBrush(on ? pal.accentSoft : (m_hover ? pal.surface2 : pal.surface));
    p.drawRoundedRect(r, rad, rad);
    if (hasFocus()) {
        p.setPen(QPen(QColor(pal.accent.red(), pal.accent.green(), pal.accent.blue(), 90), 3));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(-1, -1, 1, 1), rad + 1, rad + 1);
    }
    if (m_radio) {
        const QRectF dot(r.left() + 14, r.top() + 14, 16, 16);
        p.setPen(QPen(on ? pal.accent : pal.text2, 1.5));
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(dot);
        if (on) { p.setPen(Qt::NoPen); p.setBrush(pal.accent); p.drawEllipse(dot.adjusted(4, 4, -4, -4)); }
        p.setPen(pal.text);
        p.setFont(th->uiFont(13, QFont::DemiBold));
        p.drawText(QRectF(r.left() + 42, r.top() + 10, r.width() - 54, 22), Qt::AlignLeft | Qt::AlignVCenter, m_title);
        p.setPen(pal.text2);
        p.setFont(th->uiFont(12));
        p.drawText(QRectF(r.left() + 42, r.top() + 32, r.width() - 54, r.height() - 38), Qt::AlignLeft | Qt::TextWordWrap, m_sub);
        return;
    }
    qreal y = r.top() + 16;
    if (!m_badge.isEmpty()) {
        p.setFont(th->uiFont(11, QFont::DemiBold));
        const int w = p.fontMetrics().horizontalAdvance(m_badge) + 20;
        const QRectF b(r.center().x() - w / 2.0, r.top() - 1, w, 20);
        p.setPen(Qt::NoPen);
        p.setBrush(pal.accent);
        p.drawRoundedRect(b, 10, 10);
        p.setPen(pal.accentText);
        p.drawText(b, Qt::AlignCenter, m_badge);
        y += 6;
    }
    if (on) {      // check mark in the corner
        const QRectF c(r.right() - 26, r.top() + 8, 18, 18);
        p.setPen(Qt::NoPen);
        p.setBrush(pal.accent);
        p.drawEllipse(c);
        Theme::drawGlyph(p, Theme::Check, c.adjusted(3, 3, -3, -3), pal.accentText);
    }
    if (m_preview) {
        const QRectF pr(r.left() + 14, y, r.width() - 28, 84);
        p.save();
        QPainterPath clip;
        clip.addRoundedRect(pr, 8, 8);
        p.setClipPath(clip);
        m_preview(p, pr);
        p.restore();
        y += 94;
    }
    if (m_glyph >= 0) {
        const QRectF ic(r.center().x() - 16, y, 32, 32);
        Theme::drawGlyph(p, Theme::Glyph(m_glyph), ic, on ? pal.accent : pal.text);
        y += 42;
    }
    p.setPen(pal.text);
    p.setFont(th->headerFont(16, QFont::DemiBold));
    p.drawText(QRectF(r.left() + 10, y, r.width() - 20, 24), Qt::AlignCenter, m_title);
    y += 26;
    if (!m_sub.isEmpty()) {
        p.setPen(pal.text2);
        p.setFont(th->uiFont(12));
        const QRectF sr(r.left() + 14, y, r.width() - 28, 200);
        const QRectF used = p.boundingRect(sr, Qt::AlignHCenter | Qt::TextWordWrap, m_sub);
        p.drawText(sr, Qt::AlignHCenter | Qt::TextWordWrap, m_sub);
        y += used.height() + 8;
    }
    p.setFont(th->uiFont(12));
    for (const QString& b : m_bullets) {
        Theme::drawGlyph(p, Theme::Check, QRectF(r.left() + 16, y + 3, 12, 12), pal.accent);
        p.setPen(pal.text);
        p.drawText(QRectF(r.left() + 34, y, r.width() - 46, 18), Qt::AlignLeft | Qt::AlignVCenter, b);
        y += 21;
    }
    if (!m_footer.isEmpty()) {
        p.setPen(pal.muted);
        p.setFont(th->uiFont(11));
        p.drawText(QRectF(r.left() + 14, r.bottom() - 26, r.width() - 28, 20), Qt::AlignCenter, m_footer);
    }
}

// ======================================================================= SettingRow
SettingRow::SettingRow(const QString& title, const QString& description, QWidget* control, QWidget* parent)
    : QWidget(parent), m_search((title + " " + description).toLower()) {
    m_lay = new QHBoxLayout(this);
    m_lay->setContentsMargins(0, 8, 0, 8);
    m_lay->setSpacing(16);
    auto* col = new QVBoxLayout;
    col->setSpacing(2);
    auto* t = new QLabel(title, this);
    t->setFont(Theme::instance()->uiFont(13, QFont::Medium));
    col->addWidget(t);
    if (!description.isEmpty()) {
        auto* d = ui::caption(description, this);
        col->addWidget(d);
    }
    m_lay->addLayout(col, 1);
    if (control) {
        control->setParent(this);
        m_lay->addWidget(control, 0, Qt::AlignVCenter);
    }
}

void SettingRow::setResetAction(std::function<void()> reset) {
    auto* b = new QPushButton(tr("Reset"), this);
    b->setObjectName("Ghost");
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(tr("Back to the default for this setting"));
    connect(b, &QPushButton::clicked, this, [reset] { if (reset) reset(); });
    m_lay->insertWidget(m_lay->count() - 1, b, 0, Qt::AlignVCenter);
}

// ======================================================================= RdDialog
RdDialog::RdDialog(QWidget* parent, const QString& title, const QString& subtitle, int glyph)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 20, 24, 30);
    m_card = new QWidget(this);
    auto* lay = new QVBoxLayout(m_card);
    lay->setContentsMargins(24, 22, 24, 18);
    lay->setSpacing(10);
    if (glyph >= 0) {
        auto* ic = new QLabel(m_card);
        ic->setPixmap(ui::glyphBadge(Theme::Glyph(glyph), 40, Theme::instance()->accent()));
        lay->addWidget(ic, 0, Qt::AlignHCenter);
    }
    auto* t = ui::heading(title, 3, m_card);
    t->setAlignment(glyph >= 0 ? Qt::AlignHCenter : Qt::AlignLeft);
    lay->addWidget(t);
    if (!subtitle.isEmpty()) {
        auto* s = ui::body(subtitle, m_card, true);
        s->setAlignment(glyph >= 0 ? Qt::AlignHCenter : Qt::AlignLeft);
        lay->addWidget(s);
    }
    m_content = new QVBoxLayout;
    m_content->setSpacing(10);
    lay->addLayout(m_content);
    m_footer = new QHBoxLayout;
    m_footer->setContentsMargins(0, 10, 0, 0);
    m_footer->setSpacing(8);
    m_footer->addStretch(1);
    lay->addLayout(m_footer);
    outer->addWidget(m_card);
    FloatCard::paintCardBehind(this, m_card, Theme::instance()->metrics().radiusXl);
    setCardWidth(460);
}

QPushButton* RdDialog::addButton(const QString& text, int role) {
    QPushButton* b = role == 1 ? ui::primary(text, m_card) : role == 2 ? ui::ghost(text, m_card) : ui::secondary(text, m_card);
    if (role == 2) m_footer->insertWidget(0, b);
    else m_footer->addWidget(b);
    if (role == 1) b->setDefault(true);
    return b;
}

void RdDialog::setCardWidth(int w) { m_card->setFixedWidth(w); adjustSize(); }

void RdDialog::paintEvent(QPaintEvent* e) { QDialog::paintEvent(e); }

void RdDialog::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    adjustSize();
    QWidget* anchor = parentWidget() ? parentWidget()->window() : nullptr;
    const QRect area = anchor ? anchor->geometry() : (QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->availableGeometry() : QRect());
    move(area.center() - QPoint(width() / 2, height() / 2));
}

void RdDialog::mousePressEvent(QMouseEvent* e) { m_drag = e->globalPosition().toPoint() - frameGeometry().topLeft(); }
void RdDialog::mouseMoveEvent(QMouseEvent* e) { if (e->buttons() & Qt::LeftButton) move(e->globalPosition().toPoint() - m_drag); }

} // namespace sb
