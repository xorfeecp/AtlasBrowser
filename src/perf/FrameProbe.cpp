#include "perf/FrameProbe.h"
#include <QAbstractEventDispatcher>
#include <QCoreApplication>
#include <QEvent>
#include <QJsonArray>
#include <QMouseEvent>
#include <QThread>
#include <QWidget>
#include <algorithm>

namespace sb {

FrameProbe::FrameProbe(QObject* parent) : QObject(parent) {}
FrameProbe::~FrameProbe() { stop(); }

namespace {
struct Frame { qint64 start; qint64 child; };
QVector<Frame>& stack() { static QVector<Frame> s; return s; }
QElapsedTimer& clock() { static QElapsedTimer c; if (!c.isValid()) c.start(); return c; }
}

void FrameProbe::eventBegin() { stack().push_back({clock().nsecsElapsed(), 0}); }

void FrameProbe::eventEnd(QObject* receiver, QEvent* e) {
    if (stack().isEmpty()) return;
    const Frame f = stack().takeLast();
    const qint64 total = clock().nsecsElapsed() - f.start;
    if (!stack().isEmpty()) stack().last().child += total;
    const double selfMs = (total - f.child) / 1e6;
    FrameProbe* p = s_active;
    if (!p || selfMs < 0.5 || !receiver) return;
    QString key = QString::fromLatin1(receiver->metaObject()->className());
    if (!receiver->objectName().isEmpty()) key += QStringLiteral("#") + receiver->objectName();
    key += QStringLiteral(" / ") + QString::number(int(e->type()));
    for (const QString& label : {QStringLiteral("all"), p->m_current}) {
        if (label.isEmpty()) continue;
        p->m_sections[label].costBy[key] += selfMs;
        if (label == QLatin1String("all") && p->m_current == QLatin1String("all")) break;
    }
}

QString FrameProbe::topCosts(const QString& label, int n) const {
    const auto it = m_sections.constFind(label);
    if (it == m_sections.cend()) return {};
    QList<QPair<double, QString>> v;
    for (auto c = it->costBy.cbegin(); c != it->costBy.cend(); ++c) v << qMakePair(c.value(), c.key());
    std::sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.first > b.first; });
    QStringList out;
    for (int i = 0; i < v.size() && i < n; ++i) out << QStringLiteral("%1 %2 ms").arg(v[i].second).arg(v[i].first, 0, 'f', 0);
    return out.join(", ");
}

void FrameProbe::start() {
    if (m_running) return;
    m_running = true;
    s_active = this;
    m_clock.start();
    m_sections.clear();
    m_order.clear();
    m_current.clear();
    mark(QStringLiteral("all"));
    auto* d = QAbstractEventDispatcher::instance(QThread::currentThread());
    m_awake = connect(d, &QAbstractEventDispatcher::awake, this, [this] {
        if (m_busySince < 0) m_busySince = m_clock.nsecsElapsed();
    });
    m_block = connect(d, &QAbstractEventDispatcher::aboutToBlock, this, [this] {
        if (m_busySince < 0) return;
        const qint64 now = m_clock.nsecsElapsed();
        chargePaint(now);
        const double ms = (now - m_busySince) / 1e6;
        m_busySince = -1;
        m_sections[QStringLiteral("all")].spans << ms;
        if (!m_current.isEmpty() && m_current != QLatin1String("all")) m_sections[m_current].spans << ms;
    });
    qApp->installEventFilter(this);
}

void FrameProbe::stop() {
    if (!m_running) return;
    closeSection();
    m_sections[QStringLiteral("all")].wallMs = (m_clock.nsecsElapsed() - m_sections[QStringLiteral("all")].startedNs) / 1e6;
    disconnect(m_awake);
    disconnect(m_block);
    if (s_active == this) s_active = nullptr;
    qApp->removeEventFilter(this);
    m_running = false;
}

void FrameProbe::closeSection() {
    if (m_current.isEmpty() || m_current == QLatin1String("all")) return;
    Section& s = m_sections[m_current];
    s.wallMs += (m_clock.nsecsElapsed() - s.startedNs) / 1e6;
}

void FrameProbe::mark(const QString& label) {
    closeSection();
    m_current = label;
    if (!m_sections.contains(label)) m_order << label;
    m_sections[label].startedNs = m_clock.nsecsElapsed();
}

// Paint time per widget class, approximated: the time from one widget's paint event to the next paint event (or to
// the event loop going idle) is charged to that widget. A widget's paint runs right after its paint event is
// filtered, and the repaint manager paints a window's dirty widgets back to back, so this is close to exact.
void FrameProbe::chargePaint(qint64 now) {
    if (!m_lastPaintObjClass.isEmpty()) {
        const double ms = std::min(250.0, (now - m_lastPaintAt) / 1e6);
        for (const QString& key : {QStringLiteral("all"), m_current}) {
            if (key.isEmpty()) continue;
            Section& s = m_sections[key];
            ++s.paints;
            s.paintMs += ms;
            s.paintBy[m_lastPaintObjClass] += ms;
            if (key == QLatin1String("all") && m_current == QLatin1String("all")) break;
        }
    }
    m_lastPaintObjClass.clear();
}

bool FrameProbe::eventFilter(QObject* o, QEvent* e) {
    if (m_auto) {
        QString what;
        switch (e->type()) {
        case QEvent::Resize: if (o->isWidgetType() && static_cast<QWidget*>(o)->isWindow()) what = QStringLiteral("resizing a window"); break;
        case QEvent::KeyPress: what = QStringLiteral("typing"); break;
        case QEvent::Wheel: what = QStringLiteral("scrolling"); break;
        case QEvent::MouseMove:
            if (static_cast<QMouseEvent*>(e)->buttons() != Qt::NoButton) what = QStringLiteral("dragging");
            else if (m_current == QLatin1String("idle")) what = QStringLiteral("moving the mouse");
            break;
        case QEvent::MouseButtonPress: what = QStringLiteral("clicking"); break;
        default: break;
        }
        const qint64 now = m_clock.nsecsElapsed();
        if (!what.isEmpty()) {
            m_lastInput = now;
            if (what != m_current) mark(what);
        } else if (m_current != QLatin1String("idle") && now - m_lastInput > 400'000'000LL) {
            mark(QStringLiteral("idle"));
        }
    }
    if (e->type() == QEvent::Paint && o->isWidgetType()) {
        const qint64 now = m_clock.nsecsElapsed();
        chargePaint(now);
        m_lastPaintObjClass = QString::fromLatin1(o->metaObject()->className());
        m_lastPaintAt = now;
    }
    return false;
}

FrameProbe::Stats FrameProbe::stats(const QString& label) const {
    Stats st;
    const auto it = m_sections.constFind(label);
    if (it == m_sections.cend()) return st;
    QVector<double> v = it->spans;
    st.spans = v.size();
    st.wallMs = it->wallMs;
    if (m_running && (label == m_current || label == QLatin1String("all")))
        st.wallMs += (m_clock.nsecsElapsed() - it->startedNs) / 1e6;
    st.paints = it->paints;
    st.paintMs = it->paintMs;
    double worst = 0;
    for (auto p = it->paintBy.cbegin(); p != it->paintBy.cend(); ++p)
        if (p.value() > worst) { worst = p.value(); st.slowestPaint = p.key(); }
    if (v.isEmpty()) return st;
    std::sort(v.begin(), v.end());
    for (double d : v) { st.busyMs += d; if (d > 16.7) ++st.longFrames; if (d > 50) ++st.veryLong; }
    st.maxMs = v.last();
    st.p95Ms = v[std::min<int>(v.size() - 1, int(v.size() * 0.95))];
    st.p50Ms = v[v.size() / 2];
    return st;
}

QString FrameProbe::summary(const QString& label) const {
    const Stats s = stats(label);
    return QStringLiteral("UI thread busy %1% of %2 ms; longest %3 ms, p95 %4 ms; %5 frame(s) over 16.7 ms, %6 over 50 ms; "
                          "%7 paints, %8 ms painting%9")
        .arg(s.wallMs > 0 ? s.busyMs / s.wallMs * 100 : 0, 0, 'f', 0).arg(s.wallMs, 0, 'f', 0)
        .arg(s.maxMs, 0, 'f', 1).arg(s.p95Ms, 0, 'f', 1).arg(s.longFrames).arg(s.veryLong)
        .arg(s.paints).arg(s.paintMs, 0, 'f', 0)
        .arg(s.slowestPaint.isEmpty() ? QString() : QStringLiteral(" (most in ") + s.slowestPaint + ")");
}

QJsonObject FrameProbe::toJson() const {
    QJsonObject root;
    QJsonArray secs;
    for (const QString& l : QStringList{QStringLiteral("all")} + m_order) {
        if (l == QLatin1String("all") && secs.size()) continue;
        const Stats s = stats(l);
        secs.append(QJsonObject{{"label", l}, {"topCosts", topCosts(l, 8)}, {"wallMs", s.wallMs}, {"busyMs", s.busyMs}, {"maxMs", s.maxMs},
                                {"p95Ms", s.p95Ms}, {"p50Ms", s.p50Ms}, {"longFrames", s.longFrames},
                                {"over50ms", s.veryLong}, {"paints", s.paints}, {"paintMs", s.paintMs},
                                {"slowestPaint", s.slowestPaint}, {"summary", summary(l)}});
    }
    root.insert("sections", secs);
    return root;
}

} // namespace sb
