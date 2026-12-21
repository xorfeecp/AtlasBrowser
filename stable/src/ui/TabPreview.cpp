#include "ui/TabPreview.h"
#include "ui/Sidebar.h"
#include "ui/Theme.h"
#include "storage/Database.h"
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QWidget>
#include <QUrl>
#include <algorithm>

namespace sb {

namespace {

constexpr int kCardW = 220;          // the card itself; the widget adds 6px around it for the shadow
constexpr int kM = 6;

class PreviewCard : public QWidget {
public:
    PreviewCard() : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void set(const TabPreview::Data& d) {
        m_d = d;
        const int thumbH = d.thumb.isNull() ? 0 : 112 + 10;
        resize(kCardW + 2 * kM, kM + 12 + thumbH + 18 + 6 + 16 + (d.state.isEmpty() ? 0 : 20) + 12 + kM + 2);
        update();
    }
protected:
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        const QRectF card = QRectF(rect()).adjusted(kM, kM - 2, -kM, -kM - 2);
        for (int i = 4; i > 0; --i) {
            QPainterPath sh;
            sh.addRoundedRect(card.adjusted(-i * 0.5, -i * 0.5 + 2, i * 0.5, i * 0.5 + 2), 12, 12);
            p.fillPath(sh, QColor(15, 23, 42, 7));
        }
        QPainterPath path;
        path.addRoundedRect(card, 12, 12);
        p.fillPath(path, th->surface());
        p.setPen(QPen(th->dark() ? th->hairline() : QColor("#E5E7EB"), 1));
        p.drawPath(path);
        QRect in = card.toRect().adjusted(10, 10, -10, -10);
        if (!m_d.thumb.isNull()) {
            const QRect tr(in.left(), in.top(), in.width(), 112);
            QPainterPath clip;
            clip.addRoundedRect(QRectF(tr), 8, 8);
            p.save();
            p.setClipPath(clip);
            // cover-fit: fill the 200x112 box, cropped from the top of the page
            const QPixmap& pm = m_d.thumb;
            const qreal sc = std::max(qreal(tr.width()) / pm.width(), qreal(tr.height()) / pm.height());
            const QSizeF sz(pm.width() * sc, pm.height() * sc);
            p.drawPixmap(QRectF(tr.left() + (tr.width() - sz.width()) / 2, tr.top(), sz.width(), sz.height()), pm, pm.rect());
            p.restore();
            p.setPen(QPen(th->hairline(), 1));
            p.drawPath(clip);
            in.setTop(tr.bottom() + 10);
        } else {
            in.setTop(in.top() + 2);
        }
        m_d.icon.paint(&p, QRect(in.left(), in.top() + 1, 16, 16));
        QFont tf = th->headerFont(13, QFont::DemiBold);
        p.setFont(tf);
        p.setPen(th->text());
        p.drawText(QRect(in.left() + 22, in.top(), in.width() - 22, 18), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(tf).elidedText(m_d.title, Qt::ElideRight, in.width() - 22));
        QFont uf = th->uiFont(12);
        p.setFont(uf);
        p.setPen(th->muted());
        p.drawText(QRect(in.left(), in.top() + 24, in.width(), 16), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(uf).elidedText(m_d.url, Qt::ElideMiddle, in.width()));
        if (!m_d.state.isEmpty()) {
            p.setPen(th->text2());
            p.drawText(QRect(in.left(), in.top() + 44, in.width(), 16), Qt::AlignLeft | Qt::AlignVCenter,
                       QFontMetrics(uf).elidedText(m_d.state, Qt::ElideRight, in.width()));
        }
    }
private:
    TabPreview::Data m_d;
};

QPointer<PreviewCard>& card() {
    static QPointer<PreviewCard> c;
    if (!c) c = new PreviewCard;
    return c;
}

} // namespace

bool TabPreview::enabled() { return SidebarTree::s_previewsEnabled && Database::setting("ui.tabPreviews", true).toBool(); }

void TabPreview::show(const QPoint& anchor, const Data& d, bool centre) {
    if (!enabled()) return;
    auto* c = card().data();
    Data dd = d;
    // Show the bare domain under the title (the full address stays in the omnibox).
    const QUrl u(d.url);
    if (u.isValid() && !u.host().isEmpty()) dd.url = u.host().startsWith("www.") ? u.host().mid(4) : u.host();
    c->set(dd);
    QPoint at = centre ? QPoint(anchor.x() - c->width() / 2, anchor.y()) : anchor;
    if (QScreen* sc = QGuiApplication::screenAt(anchor)) {
        const QRect a = sc->availableGeometry();
        at.setX(std::clamp(at.x(), a.left(), std::max(a.left(), a.right() - c->width())));
        at.setY(std::clamp(at.y(), a.top(), std::max(a.top(), a.bottom() - c->height())));
    }
    c->move(at);
    c->show();
    c->raise();
}

void TabPreview::hide() { if (card()) card()->hide(); }

} // namespace sb
