#include "ui/Controls.h"
#include "ui/Theme.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>

namespace sb {

// ------------------------------------------------------------ ToggleSwitch
ToggleSwitch::ToggleSwitch(QWidget* parent) : QAbstractButton(parent), m_anim(this, "pos") {
    setCheckable(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::TabFocus);
    setFixedSize(36, 20);
    m_anim.setDuration(140);
    m_anim.setEasingCurve(QEasingCurve::OutCubic);
}

void ToggleSwitch::nextCheckState() { QAbstractButton::nextCheckState(); }

void ToggleSwitch::checkStateSet() {
    m_anim.stop();
    m_anim.setStartValue(m_pos);
    m_anim.setEndValue(isChecked() ? 1.0 : 0.0);
    if (isVisible()) m_anim.start(); else m_pos = isChecked() ? 1.0 : 0.0;
}

void ToggleSwitch::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QColor off = th->dark() ? QColor(255, 255, 255, 50) : QColor("#D9DADF");
    QColor on = th->accent();
    QColor track(int(off.red() + (on.red() - off.red()) * m_pos), int(off.green() + (on.green() - off.green()) * m_pos),
                 int(off.blue() + (on.blue() - off.blue()) * m_pos), int(off.alpha() + (255 - off.alpha()) * m_pos));
    p.setPen(Qt::NoPen);
    p.setBrush(isEnabled() ? track : track.lighter(120));
    p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
    const qreal d = r.height() - 4;
    const qreal x = r.left() + 2 + (r.width() - d - 4) * m_pos;
    p.setBrush(QColor(0, 0, 0, 28));
    p.drawEllipse(QRectF(x, r.top() + 2.6, d, d));       // soft shadow
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(x, r.top() + 2, d, d));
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
WindowControls::WindowControls(QWidget* window, QWidget* parent) : QWidget(parent), m_window(window) {
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    auto mk = [this, lay](Theme::Glyph g, const char* name) {
        auto* b = new QToolButton(this);
        b->setObjectName(qstrcmp(name, "close") == 0 ? "CaptionClose" : "Caption");
        b->setProperty("winBtn", name);
        QIcon ic = Theme::instance()->glyph(g, 12);
        if (qstrcmp(name, "close") == 0) ic.addPixmap(Theme::instance()->glyph(g, 12, Qt::white).pixmap(12, 12), QIcon::Active);
        b->setIcon(ic);
        b->setIconSize({12, 12});
        b->setAutoRaise(true);
        b->setFixedSize(46, 34);           // flush Windows caption buttons, full header height
        b->setFocusPolicy(Qt::NoFocus);
        lay->addWidget(b);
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
        min->setIcon(Theme::instance()->glyph(Theme::Minimize, 14));
        close->setIcon(Theme::instance()->glyph(Theme::Close, 14));
        sync();
    });
}

void WindowControls::sync() {
    m_max->setIcon(Theme::instance()->glyph(m_window->isMaximized() ? Theme::Restore : Theme::Maximize, 12));
}

void WindowControls::setButtonHeight(int h) {
    for (auto* b : findChildren<QToolButton*>()) b->setFixedSize(46, h);
}

} // namespace sb
