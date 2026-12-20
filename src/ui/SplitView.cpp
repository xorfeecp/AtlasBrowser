#include "ui/SplitView.h"
#include "ui/BrowserTab.h"
#include "ui/Theme.h"
#include <QPainter>
#include <QSplitter>
#include <QVBoxLayout>

namespace sb {

SplitView::SplitView(QWidget* parent) : QWidget(parent) {
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(2, 2, 2, 2); // room for the focused-pane outline
}

QList<BrowserTab*> SplitView::tabs() const {
    QList<BrowserTab*> out;
    for (const auto& t : m_tabs) if (t) out.push_back(t);
    return out;
}

bool SplitView::addTab(BrowserTab* t) {
    if (!t || contains(t) || tabs().size() >= 4) return false;
    m_tabs.push_back(t);
    connect(t, &QObject::destroyed, this, [this] { QMetaObject::invokeMethod(this, &SplitView::relayout, Qt::QueuedConnection); });
    if (t->view()) connect(t->view(), &WebView::pageFocused, this, [this, t] { setFocusedTab(t); });
    connect(t, &BrowserTab::viewCreated, this, [this, t](WebView* v) {
        connect(v, &WebView::pageFocused, this, [this, t] { setFocusedTab(t); });
    });
    relayout();
    setFocusedTab(t);
    return true;
}

void SplitView::removeTab(BrowserTab* t) {
    m_tabs.removeAll(QPointer<BrowserTab>(t));
    disconnect(t, nullptr, this, nullptr);
    if (t->view()) disconnect(t->view(), nullptr, this, nullptr);
    t->setParent(nullptr);
    if (m_focused == t) m_focused = tabs().isEmpty() ? nullptr : tabs().first();
    relayout();
}

QList<BrowserTab*> SplitView::releaseAll() {
    const auto all = tabs();
    for (auto* t : all) removeTab(t);
    return all;
}

void SplitView::setFocusedTab(BrowserTab* t) {
    if (m_focused == t) return;
    m_focused = t;
    update();
    emit focusedTabChanged(t);
}

QList<int> SplitView::sizes() const {
    if (!m_outer) return {};
    QList<int> s = m_outer->sizes();
    for (int i = 0; i < m_outer->count(); ++i)
        if (auto* inner = qobject_cast<QSplitter*>(m_outer->widget(i))) s += inner->sizes();
    return s;
}

void SplitView::setSizes(const QList<int>& s) {
    if (!m_outer || s.isEmpty()) return;
    const int n = m_outer->count();
    if (s.size() >= n) m_outer->setSizes(s.mid(0, n));
}

void SplitView::relayout() {
    const auto list = tabs();
    // Unparent everything from the old splitters (keeps the native windows alive).
    for (auto* t : list) t->setParent(this);
    delete m_outer;
    m_outer = nullptr;
    if (list.isEmpty()) return;

    auto makeSplitter = [](Qt::Orientation o, QWidget* parent) {
        auto* s = new QSplitter(o, parent);
        s->setHandleWidth(6);
        s->setStyleSheet("QSplitter::handle{background:transparent;}");
        s->setChildrenCollapsible(false);
        s->setOpaqueResize(true);
        return s;
    };
    if (list.size() == 4) {
        m_outer = makeSplitter(Qt::Vertical, this);
        auto* top = makeSplitter(Qt::Horizontal, m_outer);
        auto* bottom = makeSplitter(Qt::Horizontal, m_outer);
        top->addWidget(list[0]); top->addWidget(list[1]);
        bottom->addWidget(list[2]); bottom->addWidget(list[3]);
    } else {
        m_outer = makeSplitter(Qt::Horizontal, this);
        for (auto* t : list) m_outer->addWidget(t);
        QList<int> even(list.size(), 1000);
        m_outer->setSizes(even);
    }
    layout()->addWidget(m_outer);
    for (auto* t : list) { t->show(); t->activate(); }
}

void SplitView::paintEvent(QPaintEvent*) {
    // Each pane is a white 10px card; the focused one gets an accent outline, the rest a hairline.
    if (tabs().size() < 2) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    auto* th = Theme::instance();
    for (auto* t : tabs()) {
        const QRectF r(QRect(t->mapTo(this, QPoint(0, 0)), t->size()));
        const bool focused = t == m_focused;
        p.setPen(QPen(focused ? th->accent() : th->hairline(), focused ? 2.0 : 1.0));
        p.setBrush(Qt::NoBrush);
        const qreal grow = focused ? 1.0 : 0.5;
        p.drawRoundedRect(r.adjusted(-grow, -grow, grow, grow), 10 + grow, 10 + grow);
    }
}

} // namespace sb
