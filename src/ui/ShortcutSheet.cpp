#include "ui/ShortcutSheet.h"
#include "features/Commands.h"
#include "ui/Modal.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScrollArea>
#include <QVBoxLayout>
#include <algorithm>

namespace sb {

static QPointer<ShortcutSheet> g_sheet;

namespace {
// [Ctrl] [Shift] [K] keycaps.
class Caps : public QWidget {
public:
    Caps(const QString& seq, QWidget* parent) : QWidget(parent) {
        m_parts = seq.split('+', Qt::SkipEmptyParts);
        if (seq.endsWith("++")) m_parts << "+";
        const QFont f = Theme::instance()->uiFont(11, QFont::DemiBold);
        int w = 0;
        for (const auto& p : m_parts) w += QFontMetrics(f).horizontalAdvance(p) + 14 + 4;
        setFixedSize(std::max(24, w), 22);
    }
protected:
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QFont f = th->uiFont(11, QFont::DemiBold);
        p.setFont(f);
        int x = 0;
        for (const auto& part : m_parts) {
            const int w = QFontMetrics(f).horizontalAdvance(part) + 14;
            const QRectF r(x + 0.5, 0.5, w - 1, height() - 3);
            QPainterPath path;
            path.addRoundedRect(r, 5, 5);
            p.fillPath(path.translated(0, 1.5), th->dark() ? th->hairline() : QColor("#E5E7EB"));
            p.fillPath(path, th->surface());
            p.setPen(QPen(th->dark() ? th->hairline() : QColor("#E5E7EB"), 1));
            p.drawPath(path);
            p.setPen(th->text());
            p.drawText(r, Qt::AlignCenter, part);
            x += w + 4;
        }
    }
private:
    QStringList m_parts;
};
} // namespace

ShortcutSheet::ShortcutSheet(QWidget* owner)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_owner(owner) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    auto* th = Theme::instance();
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24 + 22, 24 + 18, 24 + 22, 24 + 18);
    outer->setSpacing(4);
    auto* title = new QLabel(tr("Keyboard shortcuts"), this);
    title->setFont(th->headerFont(18, QFont::Bold));
    outer->addWidget(title);
    auto* sub = new QLabel(tr("Change any of them in Settings › Keyboard Shortcuts. Ctrl+/ or Esc closes this card."), this);
    sub->setFont(th->uiFont(12));
    sub->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    outer->addWidget(sub);
    outer->addSpacing(10);

    struct Row { QString title, keys; };
    QList<Row> rows;
    for (const Command& c : Commands::instance()->all())
        if (!c.shortcut.isEmpty()) rows << Row{c.title, c.shortcut.toString(QKeySequence::NativeText)};
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.title.localeAwareCompare(b.title) < 0; });
    rows << Row{tr("Favourite / tab 1–8"), "Ctrl+1"} << Row{tr("Switch Space"), "Ctrl+Alt+1"}
         << Row{tr("Background tab (links)"), tr("Middle-click")} << Row{tr("Keyboard shortcuts"), "Ctrl+/"};

    auto* scroll = new QScrollArea(this);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea,QScrollArea>QWidget>QWidget{background:transparent;}");
    auto* body = new QWidget;
    auto* grid = new QGridLayout(body);
    grid->setContentsMargins(0, 0, 6, 0);
    grid->setHorizontalSpacing(28);
    grid->setVerticalSpacing(6);
    const int half = int((rows.size() + 1) / 2);
    for (int i = 0; i < rows.size(); ++i) {
        auto* line = new QWidget(body);
        auto* h = new QHBoxLayout(line);
        h->setContentsMargins(0, 2, 0, 2);
        h->setSpacing(10);
        auto* name = new QLabel(rows[i].title, line);
        name->setFont(th->uiFont(13));
        name->setMinimumWidth(10);
        h->addWidget(name, 1);
        h->addWidget(new Caps(rows[i].keys, line), 0, Qt::AlignRight | Qt::AlignVCenter);
        grid->addWidget(line, i % half, i / half);
    }
    grid->setRowStretch(half, 1);
    scroll->setWidget(body);
    outer->addWidget(scroll, 1);

    const QRect g = owner->window()->frameGeometry();
    const int w = std::min(760, g.width() - 60) + 2 * 24;
    const int h = std::min(std::max(260, 120 + half * 30), g.height() - 60) + 2 * 24;
    resize(w, h);
    move(g.center() - QPoint(w / 2, h / 2));
}

void ShortcutSheet::toggle(QWidget* owner) {
    if (g_sheet) { g_sheet->close(); return; }
    FloatCard::closeAllPopovers();
    g_sheet = new ShortcutSheet(owner);
    Scrim::acquire(owner, g_sheet);
    g_sheet->show();
    g_sheet->raise();
    g_sheet->activateWindow();
    Scrim::acquire(owner, g_sheet);
}

void ShortcutSheet::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    FloatCard::paintCard(p, QRectF(rect()).adjusted(24, 24, -24, -24), 14, Theme::instance()->surface());
}

void ShortcutSheet::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape || (e->key() == Qt::Key_Slash && e->modifiers() & Qt::ControlModifier)) { close(); return; }
    QWidget::keyPressEvent(e);
}

void ShortcutSheet::hideEvent(QHideEvent* e) { Scrim::release(this); QWidget::hideEvent(e); }

bool ShortcutSheet::event(QEvent* e) {
    if (e->type() == QEvent::WindowDeactivate) close();     // click outside / another window
    return QWidget::event(e);
}

} // namespace sb
