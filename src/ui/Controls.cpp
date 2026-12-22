#include "ui/Controls.h"
#include <QAbstractButton>
#include <QFocusEvent>
#include "ui/SvgIconFactory.h"
#include "ui/Theme.h"
#include <QFontMetricsF>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QEnterEvent>
#include <cmath>
#include <algorithm>

namespace sb {

// ------------------------------------------------------------ ToggleSwitch
ToggleSwitch::ToggleSwitch(QWidget* parent) : QAbstractButton(parent), m_anim(this, "thumb") {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setFixedSize(36, 20);
    m_anim.setDuration(120);
    m_anim.setEasingCurve(QEasingCurve::OutCubic);
    // A user click flips the state inside QAbstractButton::click() with refresh blocked, so checkStateSet() is NOT
    // called for it; that left the thumb painted where it was. toggled() fires for clicks and setChecked() alike.
    connect(this, &QAbstractButton::toggled, this, [this] { syncThumb(true); });
}

void ToggleSwitch::checkStateSet() { syncThumb(true); }

void ToggleSwitch::showEvent(QShowEvent* e) {
    QAbstractButton::showEvent(e);
    syncThumb(false);                               // reopened popover: snap to the current site's value
}

void ToggleSwitch::syncThumb(bool animate) {
    const qreal target = isChecked() ? 1.0 : 0.0;
    if (m_anim.state() == QAbstractAnimation::Running && qFuzzyCompare(m_anim.endValue().toReal(), target)) return;
    m_anim.stop();
    if (animate && isVisible() && !qFuzzyCompare(m_pos + 1.0, target + 1.0)) {
        m_anim.setStartValue(m_pos);
        m_anim.setEndValue(target);
        m_anim.start();
    } else {
        m_pos = target;
    }
    update();
}

void ToggleSwitch::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    // Never paint a state the button isn't in: outside an animation the thumb sits exactly at isChecked().
    const qreal pos = m_anim.state() == QAbstractAnimation::Running ? m_pos : (isChecked() ? 1.0 : 0.0);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QColor off = th->dark() ? QColor(255, 255, 255, 50) : QColor("#E5E7EB");
    const QColor on = th->accent();
    QColor track(int(off.red() + (on.red() - off.red()) * pos), int(off.green() + (on.green() - off.green()) * pos),
                 int(off.blue() + (on.blue() - off.blue()) * pos), int(off.alpha() + (255 - off.alpha()) * pos));
    p.setPen(Qt::NoPen);
    p.setBrush(isEnabled() ? track : track.lighter(120));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const qreal d = r.height() - 4;
    const qreal x = r.left() + 2 + (r.width() - d - 4) * pos;
    p.setBrush(QColor(0, 0, 0, 28));
    p.drawEllipse(QRectF(x, r.top() + 2.6, d, d));       // soft shadow
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(x, r.top() + 2, d, d));
}

// ------------------------------------------------------------ ProgressRing
ProgressRing::ProgressRing(QWidget* button) : QWidget(button) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setGeometry(button->rect());
    button->installEventFilter(this);
    m_anim.setDuration(220);
    m_anim.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_shown = v.toDouble(); update(); });
    m_spinTimer = new QTimer(this);
    m_spinTimer->setInterval(16);
    connect(m_spinTimer, &QTimer::timeout, this, [this] { m_spin = std::fmod(m_spin + 6.0, 360.0); update(); });
    hide();
}

bool ProgressRing::eventFilter(QObject* o, QEvent* e) {
    if (o == parentWidget() && e->type() == QEvent::Resize) setGeometry(parentWidget()->rect());
    return QWidget::eventFilter(o, e);
}

void ProgressRing::setProgress(bool active, double fraction) {
    m_active = active;
    if (!active) { m_spinTimer->stop(); m_anim.stop(); m_shown = m_target = 0; hide(); return; }
    show();
    raise();
    if (fraction < 0) { m_target = -1; if (!m_spinTimer->isActive()) m_spinTimer->start(); update(); return; }
    m_spinTimer->stop();
    const double f = std::clamp(fraction, 0.0, 1.0);
    if (std::abs(f - m_target) < 0.002) return;
    m_target = f;
    m_anim.stop();
    m_anim.setStartValue(std::max(0.0, m_shown));
    m_anim.setEndValue(f);
    m_anim.start();
}

void ProgressRing::paintEvent(QPaintEvent*) {
    if (!m_active) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal d = std::min(width(), height()) - 3.0;
    const QRectF r(QPointF((width() - d) / 2.0, (height() - d) / 2.0), QSizeF(d, d));
    QColor track = Theme::instance()->accent();
    track.setAlpha(36);
    p.setPen(QPen(track, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(r);
    p.setPen(QPen(Theme::instance()->accent(), 1.5, Qt::SolidLine, Qt::RoundCap));
    if (m_target < 0) p.drawArc(r, int((90 - m_spin) * 16), -90 * 16);                  // unknown size: spinner
    else p.drawArc(r, 90 * 16, -int(360 * 16 * std::max(0.02, m_shown)));                 // clockwise from 12 o'clock
}

// -------------------------------------------------------- SegmentedControl
SegmentedControl::SegmentedControl(const QStringList& labels, QWidget* parent) : QWidget(parent), m_labels(labels) {
    setCursor(Qt::PointingHandCursor);
    setFixedHeight(28);
}

QSize SegmentedControl::sizeHint() const {
    QFontMetrics fm(Theme::instance()->uiFont(12, QFont::Medium));
    int w = 6;
    for (const auto& l : m_labels) w += fm.horizontalAdvance(l) + 26;
    return {w, 28};
}

QRectF SegmentedControl::segmentRect(int i) const {
    const qreal w = (width() - 4.0) / std::max<qsizetype>(1, m_labels.size());
    return QRectF(2 + i * w, 2, w, height() - 4);
}

void SegmentedControl::setCurrentIndex(int i, bool emitSignal) {
    if (i == m_index || i < 0 || i >= m_labels.size()) return;
    m_index = i;
    update();
    if (emitSignal) emit currentIndexChanged(i);
}

void SegmentedControl::mousePressEvent(QMouseEvent* e) {
    for (int i = 0; i < m_labels.size(); ++i)
        if (segmentRect(i).contains(e->position())) { setCurrentIndex(i, true); return; }
}

void SegmentedControl::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(th->fill());
    p.drawRoundedRect(QRectF(rect()), 9, 9);
    if (m_index >= 0 && !m_labels.isEmpty()) {
        const QRectF sel = segmentRect(m_index);
        p.setBrush(QColor(0, 0, 0, th->dark() ? 0 : 14));
        p.drawRoundedRect(sel.translated(0, 0.8), 7, 7);
        p.setBrush(th->dark() ? QColor(255, 255, 255, 34) : QColor("#FFFFFF"));
        p.drawRoundedRect(sel, 7, 7);
    }
    for (int i = 0; i < m_labels.size(); ++i) {
        p.setFont(th->uiFont(12, i == m_index ? QFont::DemiBold : QFont::Medium));
        p.setPen(i == m_index ? th->text() : th->text2());
        p.drawText(segmentRect(i), Qt::AlignCenter, m_labels[i]);
    }
}

// ----------------------------------------------------------- WindowControls
// Crisp 10x10 Lucide caption glyphs (minus / square / x), 1px strokes; close turns white on hover.
static QIcon captionIcon(Theme::Glyph g, bool isClose) {
    const QColor ink = Theme::instance()->dark() ? QColor("#E5E7EB") : QColor("#374151");
    Q_UNUSED(isClose);   // round discs: the close glyph keeps its ink on hover like the others
    return SvgIconFactory::caption(g, 10, ink, QColor());
}
WindowControls::WindowControls(QWidget* window, QWidget* parent) : QWidget(parent), m_window(window) {
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 10, 0);
    lay->setSpacing(4);
    auto mk = [this, lay](Theme::Glyph g, const char* name) {
        auto* b = new QToolButton(this);
        b->setObjectName(qstrcmp(name, "close") == 0 ? "CaptionClose" : "Caption");
        b->setProperty("winBtn", name);
        b->setIcon(captionIcon(g, qstrcmp(name, "close") == 0));
        b->setIconSize({10, 10});
        b->setAutoRaise(true);
        b->setFixedSize(30, 30);           // a 24 px disc with a 3 px margin to aim at
        b->setFocusPolicy(Qt::NoFocus);
        b->setToolTip(qstrcmp(name, "close") == 0 ? tr("Close") : qstrcmp(name, "min") == 0 ? tr("Minimise") : tr("Maximise"));
        lay->addWidget(b, 0, Qt::AlignVCenter);
        return b;
    };
    auto* min = mk(Theme::Minimize, "min");
    m_max = mk(Theme::Maximize, "max");
    auto* close = mk(Theme::Close, "close");
    connect(min, &QToolButton::clicked, m_window, [this] { m_window->showMinimized(); });
    connect(m_max, &QToolButton::clicked, m_window, [this] {
        if (m_window->isMaximized()) m_window->showNormal(); else m_window->showMaximized();
        sync();
    });
    connect(close, &QToolButton::clicked, m_window, &QWidget::close);
    connect(Theme::instance(), &Theme::changed, this, [this, min, close] {
        min->setIcon(captionIcon(Theme::Minimize, false));
        close->setIcon(captionIcon(Theme::Close, true));
        m_maxState = -1;
        sync();
    });
}

void WindowControls::sync() {
    // Called on every window resize: only re-render the glyph when the state actually flips.
    const int state = (m_window->isMaximized() ? 1 : 0) | (Theme::instance()->dark() ? 2 : 0);
    if (state == m_maxState) return;
    m_maxState = state;
    m_max->setIcon(captionIcon(m_window->isMaximized() ? Theme::Restore : Theme::Maximize, false));
}

void WindowControls::setButtonHeight(int h) {
    setFixedHeight(h);   // the discs stay 24 px, centred in the header's height
}

// -------------------------------------------------------------- PillButton
static QColor mixColor(const QColor& a, const QColor& b, qreal t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

PillButton::PillButton(QWidget* parent) : QPushButton(parent) { init(); }
PillButton::PillButton(const QString& text, QWidget* parent) : QPushButton(text, parent) { init(); }
PillButton::PillButton(const QIcon& icon, const QString& text, QWidget* parent) : QPushButton(icon, text, parent) { init(); }

void PillButton::init() {
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover);
    setFlat(true);
    setStyleSheet(QStringLiteral("QPushButton{background:transparent;border:none;padding:0;}"));   // we paint it all
    m_anim.setDuration(150);
    m_anim.setEasingCurve(QEasingCurve::OutCubic);
    connect(&m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_hp = v.toReal(); update(); });
}

void PillButton::setColors(const QColor& fill, const QColor& hover, const QColor& border, const QColor& text) {
    m_fill = fill; m_hover = hover; m_border = border; m_text = text;
    update();
}
void PillButton::setCheckedColors(const QColor& fill, const QColor& border, const QColor& text) {
    m_cFill = fill; m_cBorder = border; m_cText = text;
    update();
}

QMargins PillButton::shadowMargins() const { return m_elevate ? QMargins(3, 2, 3, 5) : QMargins(); }

QSize PillButton::sizeHint() const {
    const QFontMetrics fm(font());
    int w = 2 * m_pad + fm.horizontalAdvance(text().trimmed()) + 2;   // +2: the card's half-pixel inset and rounding
    if (!icon().isNull()) w += iconSize().width() + (text().trimmed().isEmpty() ? 0 : 6);
    const int h = std::max(fm.height() + 10, iconSize().height() + 8);
    const QMargins m = shadowMargins();
    return {w + m.left() + m.right(), h + m.top() + m.bottom()};
}

void PillButton::enterEvent(QEnterEvent* e) {
    m_anim.stop(); m_anim.setStartValue(m_hp); m_anim.setEndValue(1.0); m_anim.start();
    QPushButton::enterEvent(e);
}
void PillButton::leaveEvent(QEvent* e) {
    m_anim.stop(); m_anim.setStartValue(m_hp); m_anim.setEndValue(0.0); m_anim.start();
    QPushButton::leaveEvent(e);
}
void PillButton::changeEvent(QEvent* e) {
    QPushButton::changeEvent(e);
    if (e->type() == QEvent::EnabledChange) update();
}

void PillButton::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QRectF card = QRectF(rect()).marginsRemoved(QMarginsF(shadowMargins())).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal rad = m_radius < 0 ? card.height() / 2.0 : std::min<qreal>(m_radius, card.height() / 2.0);
    const bool dark = th->dark();
    const QColor fill = m_fill.isValid() ? m_fill : (dark ? th->surface() : QColor("#FFFFFF"));
    const QColor hover = m_hover.isValid() ? m_hover : (dark ? th->fillHover() : QColor("#F3F4F6"));
    QColor border = m_border.isValid() ? m_border : (dark ? th->hairline() : QColor("#E5E7EB"));
    QColor ink = m_text.isValid() ? m_text : (dark ? th->text() : QColor("#374151"));
    QColor bg = mixColor(fill, hover, m_hp);
    if (isChecked() || isDown()) {
        if (m_cFill.isValid()) bg = m_cFill; else if (isDown()) bg = mixColor(hover, QColor("#E5E7EB"), 0.5);
        if (isChecked() && m_cBorder.isValid()) border = m_cBorder;
        if (isChecked() && m_cText.isValid()) ink = m_cText;
    }
    QPainterPath path;
    path.addRoundedRect(card, rad, rad);
    if (m_elevate && !dark) {               // soft lift: deeper and lower as the hover progresses
        for (int i = 3; i >= 1; --i) {
            QPainterPath sh;
            const qreal grow = i * (0.6 + 0.5 * m_hp);
            sh.addRoundedRect(card.adjusted(-grow, -grow + 1 + m_hp, grow, grow + 1.5 + 1.5 * m_hp), rad + grow, rad + grow);
            p.fillPath(sh, QColor(15, 23, 42, int(5 + 5 * m_hp)));
        }
    }
    p.fillPath(path, bg);
    if (border.alpha() > 0) { p.setPen(QPen(border, 1)); p.setBrush(Qt::NoBrush); p.drawPath(path); }

    if (!isEnabled()) ink = th->muted();
    const QString t = text().trimmed();
    const QSize is = iconSize();
    const bool hasIcon = !icon().isNull();
    const QFontMetricsF fm(font());
    const QRectF inner = card.adjusted(m_pad, 0, -m_pad, 0);
    const int gap = hasIcon && !t.isEmpty() ? 6 : 0;
    // Elide only when the label really doesn't fit. Truncating the room to whole pixels used to cut a label whose
    // width equals the size hint by one pixel, which turned "Google" into "Goo...".
    const qreal natural = fm.horizontalAdvance(t);
    const qreal room = inner.width() - (hasIcon ? is.width() + gap : 0);
    const bool fits = natural <= room + 1.5;
    const qreal textW = fits ? natural : std::max<qreal>(0, room);
    const qreal contentW = (hasIcon ? is.width() + gap : 0) + textW;
    qreal x = (m_align & Qt::AlignLeft) ? inner.left() : inner.left() + (inner.width() - contentW) / 2.0;
    if (hasIcon) {
        icon().paint(&p, QRect(int(std::round(x)), int(std::round(card.center().y() - is.height() / 2.0)), is.width(), is.height()),
                     Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
        x += is.width() + gap;
    }
    if (!t.isEmpty() && textW > 0) {
        p.setFont(font());
        p.setPen(ink);
        p.drawText(QRectF(x, card.top(), textW + 2, card.height()), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextDontClip,
                   fits ? t : fm.elidedText(t, Qt::ElideRight, textW));
    }
}

// ---------------------------------------------------------- RoundedSurface
RoundedSurface* RoundedSurface::install(QWidget* w, Style s) {
    auto* f = new RoundedSurface(w, std::move(s));
    w->installEventFilter(f);
    w->setAttribute(Qt::WA_Hover);
    w->update();
    return f;
}

bool RoundedSurface::eventFilter(QObject* o, QEvent* e) {
    if (e->type() == QEvent::FocusIn) {         // a focus ring only when the keyboard brought focus here
        const auto r = static_cast<QFocusEvent*>(e)->reason();
        o->setProperty("kbdFocus", r == Qt::TabFocusReason || r == Qt::BacktabFocusReason);
    }
    if (e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave || e->type() == QEvent::FocusIn
        || e->type() == QEvent::FocusOut)
        static_cast<QWidget*>(o)->update();
    if (e->type() != QEvent::Paint) return false;
    auto* w = static_cast<QWidget*>(o);
    QPainter p(w);
    p.setRenderHint(QPainter::Antialiasing);
    QRectF card = QRectF(w->rect()).marginsRemoved(QMarginsF(m_style.inset)).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal rad = m_style.radius ? std::min(m_style.radius(), card.height() / 2.0) : 12.0;
    if (m_style.shadow && !Theme::instance()->dark()) {
        for (int i = 4; i >= 1; --i) {
            QPainterPath sh;
            sh.addRoundedRect(card.adjusted(-i * 0.75, -i * 0.5 + 1.5, i * 0.75, i * 0.9 + 2), rad + i, rad + i);
            p.fillPath(sh, QColor(15, 23, 42, 6));
        }
    }
    QPainterPath path;
    path.addRoundedRect(card, rad, rad);
    const QColor fill = m_style.fill ? m_style.fill() : Theme::instance()->surface();
    if (fill.alpha() > 0) p.fillPath(path, fill);
    const QColor border = m_style.border ? m_style.border() : QColor();
    if (border.isValid() && border.alpha() > 0) { p.setPen(QPen(border, 1)); p.setBrush(Qt::NoBrush); p.drawPath(path); }
    if (w->hasFocus() && w->property("kbdFocus").toBool() && qobject_cast<QAbstractButton*>(w)) {
        QPainterPath ring;                       // buttons: 2px accent ring, outside the fill (text fields show their own)
        ring.addRoundedRect(card.adjusted(-0.5, -0.5, 0.5, 0.5), rad + 1, rad + 1);
        p.setPen(QPen(Theme::instance()->accent(), 2));
        p.setBrush(Qt::NoBrush);
        p.drawPath(ring);
    }
    return false;          // let the widget paint its own content (text, cursor, children) on top
}

} // namespace sb
