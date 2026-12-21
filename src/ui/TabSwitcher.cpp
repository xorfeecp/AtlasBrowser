#include "ui/TabSwitcher.h"
#include "ui/BrowserTab.h"
#include "ui/Theme.h"
#include "features/FaviconCache.h"
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

namespace sb {

static constexpr int kPad = 18;      // room for the soft shadow
static constexpr int kRowH = 40;
static constexpr int kMaxRows = 9;
static constexpr int kCardW = 440;

TabSwitcher::TabSwitcher(QWidget* owner)
    : QWidget(owner ? owner->window() : nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint),
      m_owner(owner) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    m_poll.setInterval(30);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        if (!(QGuiApplication::queryKeyboardModifiers() & Qt::ControlModifier)) commit();
    });
}

void TabSwitcher::open(const QList<BrowserTab*>& mru, int startIndex, const QRect& over) {
    m_tabs.clear();
    for (auto* t : mru) if (t && m_tabs.size() < kMaxRows) m_tabs << t;
    if (m_tabs.size() < 2) return;
    m_index = std::clamp(startIndex, 0, int(m_tabs.size()) - 1);
    const int h = 52 + int(m_tabs.size()) * kRowH + 10;
    resize(kCardW + 2 * kPad, h + 2 * kPad);
    move(over.center().x() - width() / 2, over.top() + std::max(60, over.height() / 5));
    show();
    raise();
    m_poll.start();
    update();
}

void TabSwitcher::step(int delta) {
    if (m_tabs.isEmpty()) return;
    m_index = (m_index + delta + int(m_tabs.size())) % int(m_tabs.size());
    update();
}

void TabSwitcher::cancel() {
    m_poll.stop();
    hide();
}

void TabSwitcher::commit() {
    m_poll.stop();
    if (!isVisible()) return;
    hide();
    if (m_index >= 0 && m_index < m_tabs.size() && m_tabs[m_index]) emit chosen(m_tabs[m_index]);
}

QRect TabSwitcher::rowRect(int i) const { return QRect(kPad + 8, kPad + 44 + i * kRowH, kCardW - 16, kRowH - 4); }

void TabSwitcher::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF card(kPad, kPad, kCardW, height() - 2 * kPad);
    for (int i = 6; i > 0; --i) {           // cheap layered shadow
        QPainterPath s;
        s.addRoundedRect(card.adjusted(-i, -i + 4, i, i + 4), 12 + i, 12 + i);
        p.fillPath(s, QColor(15, 23, 42, 5));
    }
    QPainterPath path;
    path.addRoundedRect(card, 12, 12);
    p.fillPath(path, th->surface());
    p.setPen(QPen(th->hairline(), 1));
    p.drawPath(path);

    p.setFont(th->headerFont(13, QFont::DemiBold));
    p.setPen(th->text());
    p.drawText(QRect(kPad + 16, kPad + 12, kCardW - 32, 22), Qt::AlignVCenter | Qt::AlignLeft, tr("Switch Tab"));
    p.setFont(th->uiFont(11));
    p.setPen(th->muted());
    p.drawText(QRect(kPad + 16, kPad + 12, kCardW - 32, 22), Qt::AlignVCenter | Qt::AlignRight, tr("Release Ctrl to open"));

    for (int i = 0; i < m_tabs.size(); ++i) {
        BrowserTab* t = m_tabs[i];
        if (!t) continue;
        const QRect r = rowRect(i);
        if (i == m_index) {
            QPainterPath sel;
            sel.addRoundedRect(QRectF(r), 8, 8);
            p.fillPath(sel, th->hover());
            p.setPen(QPen(th->hairline(), 1));
            p.drawPath(sel);
        }
        const QIcon ic = t->icon().isNull() ? FaviconCache::instance()->icon(t->url()) : t->icon();
        ic.paint(&p, QRect(r.left() + 10, r.center().y() - 8, 16, 16));
        QFont f = th->uiFont(13, i == m_index ? QFont::DemiBold : QFont::Normal);
        p.setFont(f);
        p.setPen(th->text());
        const QString host = t->url().host();
        const int hostW = host.isEmpty() ? 0 : std::min(150, QFontMetrics(th->uiFont(12)).horizontalAdvance(host) + 8);
        const QRect tr_(r.left() + 36, r.top(), r.width() - 48 - hostW, r.height());
        p.drawText(tr_, Qt::AlignVCenter | Qt::AlignLeft,
                   QFontMetrics(f).elidedText(t->title().isEmpty() ? tr("New Tab") : t->title(), Qt::ElideRight, tr_.width()));
        if (hostW) {
            p.setFont(th->uiFont(12));
            p.setPen(th->muted());
            p.drawText(QRect(r.right() - hostW - 8, r.top(), hostW, r.height()), Qt::AlignVCenter | Qt::AlignRight,
                       QFontMetrics(th->uiFont(12)).elidedText(host, Qt::ElideLeft, hostW));
        }
    }
}

void TabSwitcher::mousePressEvent(QMouseEvent* e) {
    for (int i = 0; i < m_tabs.size(); ++i)
        if (rowRect(i).contains(e->pos())) { m_index = i; commit(); return; }
    cancel();
}

void TabSwitcher::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { cancel(); return; }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { commit(); return; }
    QWidget::keyPressEvent(e);
}

} // namespace sb
