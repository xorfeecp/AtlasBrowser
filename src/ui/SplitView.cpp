#include "ui/SplitView.h"
#include <functional>
#include "ui/BrowserTab.h"
#include "ui/Theme.h"
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QLabel>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace sb {

// One split pane: a 30px header (favicon, host, ×) above the page. Clicking the header focuses the pane.
class PaneFrame : public QWidget {
public:
    PaneFrame(BrowserTab* tab, SplitView* sv, std::function<void()> onClose) : QWidget(sv), m_tab(tab), m_close(std::move(onClose)) {
        auto* v = new QVBoxLayout(this);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        m_header = new QWidget(this);
        m_header->setFixedHeight(30);
        m_header->setAttribute(Qt::WA_StyledBackground);
        m_header->setObjectName("PaneHeader");
        auto* h = new QHBoxLayout(m_header);
        h->setContentsMargins(12, 0, 6, 0);
        h->setSpacing(8);
        m_icon = new QLabel(m_header);
        m_icon->setFixedSize(14, 14);
        m_text = new QLabel(m_header);
        m_text->setFont(Theme::instance()->uiFont(12));
        m_text->setStyleSheet(QString("color:%1;").arg(Theme::instance()->text2().name()));
        auto* x = new QToolButton(m_header);
        x->setObjectName("Chrome");
        x->setIcon(Theme::instance()->glyph(Theme::Close, 12, Theme::instance()->muted()));
        x->setIconSize({12, 12});
        x->setFixedSize(22, 22);
        x->setToolTip(QObject::tr("Close pane"));
        x->setFocusPolicy(Qt::NoFocus);
        QObject::connect(x, &QToolButton::clicked, this, [this] { if (m_close) m_close(); });
        h->addWidget(m_icon);
        h->addWidget(m_text, 1);
        h->addWidget(x);
        v->addWidget(m_header);
        v->addWidget(tab, 1);
        QObject::connect(tab, &BrowserTab::changed, this, [this] { sync(); });
        sync();
    }
    void sync() {
        const QIcon ic = m_tab->icon();
        m_icon->setPixmap(ic.isNull() ? Theme::instance()->glyph(Theme::Globe, 14, Theme::instance()->muted()).pixmap(14, 14)
                                      : ic.pixmap(14, 14));
        const QUrl u = m_tab->url();
        const QString t = u.isEmpty() ? m_tab->title() : (u.host().isEmpty() ? u.toString() : u.scheme() + "://" + u.host());
        m_text->setText(m_text->fontMetrics().elidedText(t, Qt::ElideRight, std::max(40, width() - 90)));
    }
protected:
    void resizeEvent(QResizeEvent* e) override { QWidget::resizeEvent(e); sync(); }
    void mousePressEvent(QMouseEvent* e) override {
        if (auto* sv = qobject_cast<SplitView*>(parentWidget())) if (e->pos().y() < 30) sv->setFocusedTab(m_tab);
    }
private:
    BrowserTab* m_tab;
    std::function<void()> m_close;
    QWidget* m_header;
    QLabel* m_icon;
    QLabel* m_text;
};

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

QWidget* SplitView::pane(BrowserTab* t) {
    QPointer<BrowserTab> tab(t);
    auto* f = new PaneFrame(t, this, [this, tab] { if (tab) emit closePaneRequested(tab); });
    m_panes.insert(t, f);
    return f;
}

void SplitView::relayout() {
    m_panes.clear();
    const auto list = tabs();
    // Unparent everything from the old splitters (keeps the native windows alive).
    for (auto* t : list) t->setParent(this);      // rescue the native pages before the old panes are destroyed
    delete m_outer;
    m_outer = nullptr;
    if (list.isEmpty()) return;

    auto makeSplitter = [](Qt::Orientation o, QWidget* parent) {
        auto* s = new QSplitter(o, parent);
        s->setHandleWidth(4);   // 4px draggable gutter between the two cards
        s->setStyleSheet("QSplitter::handle{background:transparent;}");
        s->setChildrenCollapsible(false);
        s->setOpaqueResize(true);
        return s;
    };
    if (list.size() == 4) {
        m_outer = makeSplitter(Qt::Vertical, this);
        auto* top = makeSplitter(Qt::Horizontal, m_outer);
        auto* bottom = makeSplitter(Qt::Horizontal, m_outer);
        top->addWidget(pane(list[0])); top->addWidget(pane(list[1]));
        bottom->addWidget(pane(list[2])); bottom->addWidget(pane(list[3]));
    } else {
        m_outer = makeSplitter(Qt::Horizontal, this);
        for (auto* t : list) m_outer->addWidget(pane(t));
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
        QWidget* pf = m_panes.value(t);
        if (!pf) continue;
        const QRectF r(QRect(pf->mapTo(this, QPoint(0, 0)), pf->size()));
        const bool focused = t == m_focused;
        p.setPen(QPen(focused ? th->accent() : th->hairline(), focused ? 2.0 : 1.0));
        p.setBrush(Qt::NoBrush);
        const qreal grow = focused ? 1.0 : 0.5;
        p.drawRoundedRect(r.adjusted(-grow, -grow, grow, grow), 10 + grow, 10 + grow);
    }
}

} // namespace sb
