#include <QRegularExpression>
#include "ui/AccountBar.h"
#include "ui/Popovers.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include "ui/Modal.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <algorithm>
#include <QGraphicsDropShadowEffect>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>
#include <QPointer>
#include <QDateTime>

namespace sb {

static qint64& g_accountPopClosedAtRef() { static qint64 t = 0; return t; }

static QColor profileColor(const Profile& p) {
    if (p.color.isValid()) return p.color;
    const auto pal = Workspace::palette();
    return pal.isEmpty() ? QColor("#6366F1") : pal[qHash(p.id) % pal.size()];
}

// "Personal • you@gmail.com" -> {"Personal", "you@gmail.com"}. A bare e-mail gets a friendly label on the top line.
struct ProfileLabel { QString name, email; };
static ProfileLabel splitProfile(const Profile& pr) {
    static const QRegularExpression mail(QStringLiteral(R"([A-Za-z0-9._%+\-]+@[A-Za-z0-9.\-]+\.[A-Za-z]{2,})"));
    ProfileLabel out;
    const auto m = mail.match(pr.name);
    if (!m.hasMatch()) { out.name = pr.name.trimmed(); return out; }
    out.email = m.captured(0);
    QString rest = QString(pr.name).remove(m.capturedStart(0), m.capturedLength(0));
    static const QRegularExpression seps(QStringLiteral(R"([\s•·|<>()\[\],\-–—]+)"));
    rest = rest.replace(seps, QStringLiteral(" ")).trimmed();
    if (rest.isEmpty()) {
        const auto profiles = Workspace::instance()->profiles();
        const bool first = !profiles.isEmpty() && profiles.first().id == pr.id;
        rest = first ? QObject::tr("Personal") : out.email.section('@', 0, 0);
        if (!first && !rest.isEmpty()) rest[0] = rest[0].toUpper();
    }
    out.name = rest;
    return out;
}

// Two lines: profile name on top, e-mail elided (never cut mid-letter) underneath.
static void drawProfileText(QPainter& p, const QRect& box, const Profile& pr, bool bold) {
    auto* th = Theme::instance();
    const ProfileLabel l = splitProfile(pr);
    const QFont nf = th->uiFont(13, bold ? QFont::DemiBold : QFont::Medium);
    if (l.email.isEmpty()) {
        p.setFont(nf);
        p.setPen(th->text());
        p.drawText(box, Qt::AlignVCenter | Qt::AlignLeft, QFontMetrics(nf).elidedText(l.name, Qt::ElideRight, box.width()));
        return;
    }
    const QFont ef = th->uiFont(11);
    const QFontMetrics nm(nf), em(ef);
    const int total = nm.height() + em.height();
    const int top = box.top() + (box.height() - total) / 2;
    p.setFont(nf);
    p.setPen(th->text());
    p.drawText(QRect(box.left(), top, box.width(), nm.height()), Qt::AlignVCenter | Qt::AlignLeft,
               nm.elidedText(l.name, Qt::ElideRight, box.width()));
    p.setFont(ef);
    p.setPen(th->muted());
    p.drawText(QRect(box.left(), top + nm.height(), box.width(), em.height()), Qt::AlignVCenter | Qt::AlignLeft,
               em.elidedText(l.email, Qt::ElideRight, box.width()));
}

static void drawAvatar(QPainter& p, const QRectF& r, const Profile& pr) {
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    // A soft disc in the profile's colour with a drawn person, not a bare coloured letter.
    QColor bg = profileColor(pr);
    bg.setAlpha(Theme::instance()->dark() ? 90 : 46);
    p.setBrush(bg);
    p.drawEllipse(r);
    const qreal g = r.height() * 0.56;
    Theme::drawGlyph(p, Theme::User, QRectF(r.center().x() - g / 2, r.center().y() - g / 2, g, g),
                     Theme::instance()->dark() ? profileColor(pr).lighter(150) : profileColor(pr).darker(135));
}

// ---------------------------------------------------------------- popover
class AccountPopover : public QWidget {
public:
    explicit AccountPopover(QWidget* owner) : QWidget(nullptr, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_owner(owner) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        auto* th = Theme::instance();
        auto* ws = Workspace::instance();
        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(14, 10, 14, 18);
        auto* card = new QWidget(this);
        card->setObjectName("PopCard");
        FloatCard::paintCardBehind(this, card, 12);
        Q_UNUSED(th);
        outer->addWidget(card);
        auto* lay = new QVBoxLayout(card);
        lay->setContentsMargins(6, 6, 6, 6);
        lay->setSpacing(2);

        const QString cur = ws->currentSpace().profileId;
        for (const auto& pr : ws->profiles()) lay->addWidget(new Row(this, Row::Account, pr.id, pr.id == cur));
        lay->addWidget(new Row(this, Row::Divider, {}, false));
        lay->addWidget(new Row(this, Row::Rename, cur, false));
        lay->addWidget(new Row(this, Row::Tint, cur, false));
        lay->addWidget(new Row(this, Row::Add, {}, false));
        // Never squeezed to the sidebar's width (52px rail, narrow sidebars): the visible card is at least 280px.
        constexpr int kMinCard = 280, kShadowX = 14 + 14;
        setMinimumWidth(kMinCard + kShadowX);
        setFixedWidth(std::max(owner->width() + 4, kMinCard + kShadowX));
    }

    void showAbove(QWidget* bar) {
        Scrim::acquire(bar, this);
        adjustSize();
        const QPoint tl = bar->mapToGlobal(QPoint(-2, 0));
        QPoint pos(tl.x(), tl.y() - height() + 6);
        if (QScreen* sc = QGuiApplication::screenAt(tl)) {       // keep the card within 8px of the screen edges
            const QRect a = sc->availableGeometry().adjusted(8 - 14, 8 - 10, 14 - 8, 18 - 8);   // minus the shadow margins
            pos.setX(std::clamp(pos.x(), a.left(), std::max(a.left(), a.right() - width())));
            pos.setY(std::clamp(pos.y(), a.top(), std::max(a.top(), a.bottom() - height())));
        }
        move(pos);
        show();
        Scrim::acquire(bar, this);   // keep the popover above the scrim
    }

protected:
    void hideEvent(QHideEvent* e) override { Scrim::release(this); g_accountPopClosedAtRef() = QDateTime::currentMSecsSinceEpoch(); QWidget::hideEvent(e); }
    void closeEvent(QCloseEvent* e) override { Scrim::release(this); QWidget::closeEvent(e); }

private:
    class Row : public QWidget {
    public:
        enum Kind { Account, Divider, Rename, Add, Tint };
        Row(AccountPopover* pop, Kind k, const QString& id, bool current) : QWidget(pop), m_pop(pop), m_kind(k), m_id(id), m_cur(current) {
            setFixedHeight(k == Divider ? 9 : k == Account ? 42 : 36);
            setAttribute(Qt::WA_Hover);
            setCursor(k == Divider ? Qt::ArrowCursor : Qt::PointingHandCursor);
            if (k == Tint) { setToolTip(tr("Crisp White · Warm Sand · Mist Blue · Sage · Soft Lavender")); }
        }
    protected:
        void enterEvent(QEnterEvent*) override { m_hover = true; update(); }
        void leaveEvent(QEvent*) override { m_hover = false; update(); }
        void mouseReleaseEvent(QMouseEvent* e) override {
            if (e->button() != Qt::LeftButton || m_kind == Divider || !rect().contains(e->pos())) return;
            if (m_kind == Tint) {                      // pick a pastel chrome tint for this profile; popover stays open
                const int i = swatchAt(e->pos());
                if (i < -1) return;
                Theme::setProfileTintIndex(m_id, i);
                const auto tints = Theme::spaceTints();
                Theme::instance()->setTint(i >= 0 ? QColor(tints[i].hex) : QColor());
                update();
                return;
            }
            QWidget* owner = m_pop->m_owner;
            const QString id = m_id;
            const Kind k = m_kind;
            m_pop->close();
            if (k == Account) AccountBar::switchToProfile(id);
            else if (k == Add) AccountBar::addProfileInteractive(owner);
            else if (k == Rename) {
                const Profile pr = Workspace::instance()->profile(id);
                bool ok = false;
                const QString n = CustomModalDialog::getText(owner, tr("Rename Account"),
                                                             tr("Name (for example Personal • you@gmail.com)"), pr.name, &ok);
                if (ok && !n.isEmpty()) Workspace::instance()->renameProfile(id, n);
            }
        }
        void paintEvent(QPaintEvent*) override {
            auto* th = Theme::instance();
            QPainter p(this);
            p.setRenderHint(QPainter::Antialiasing);
            if (m_kind == Divider) { p.setPen(th->hairline()); p.drawLine(8, 4, width() - 8, 4); return; }
            if (m_kind == Tint) {
                p.setFont(th->uiFont(12));
                p.setPen(th->text2());
                p.drawText(QRect(14, 0, labelWidth(), height()), Qt::AlignVCenter | Qt::AlignLeft, tr("Space tint"));
                const auto tints = Theme::spaceTints();
                const int cur = Theme::profileTintIndex(m_id);
                for (int i = 0; i < tints.size(); ++i) {
                    const QRectF c = swatch(i);
                    p.setPen(QPen(QColor("#D1D5DB"), 1));
                    p.setBrush(QColor(tints[i].hex));
                    p.drawEllipse(c);
                    if (i == cur) { p.setBrush(Qt::NoBrush); p.setPen(QPen(th->accent(), 2)); p.drawEllipse(c.adjusted(-3, -3, 3, 3)); }
                }
                return;
            }
            if (m_hover && m_kind != Tint) { p.setPen(Qt::NoPen); p.setBrush(th->fill()); p.drawRoundedRect(rect(), 8, 8); }
            const QFont f = th->uiFont(13, m_cur ? QFont::DemiBold : QFont::Medium);
            p.setFont(f);
            p.setPen(th->text());
            if (m_kind == Account) {
                const Profile pr = Workspace::instance()->profile(m_id);
                drawAvatar(p, QRectF(10, (height() - 22) / 2.0, 22, 22), pr);
                drawProfileText(p, QRect(42, 0, width() - 42 - 34, height()), pr, m_cur);
                if (m_cur) th->glyph(Theme::Check, 14, th->text()).paint(&p, QRect(width() - 28, (height() - 14) / 2, 14, 14));
            } else {
                const bool add = m_kind == Add;
                th->glyph(add ? Theme::Add : Theme::Text, 14, th->text2()).paint(&p, QRect(14, (height() - 14) / 2, 14, 14));
                p.setPen(th->text2());
                const QRect tr2(42, 0, width() - 42 - 16, height());   // 16px right padding: never touches the edge
                p.drawText(tr2, Qt::AlignVCenter | Qt::AlignLeft,
                           QFontMetrics(f).elidedText(add ? tr("Add Google Account / Profile") : tr("Rename Account…"),
                                                      Qt::ElideRight, tr2.width()));
            }
        }
    private:
        int labelWidth() const { return QFontMetrics(Theme::instance()->uiFont(12)).horizontalAdvance(tr("Space tint")) + 2; }
        // Swatches start 12px after the "Space tint" label (never over it) and stay right-aligned when there is room.
        QRectF swatch(int i) const {
            const int n = int(Theme::spaceTints().size());
            const int rightStart = width() - 14 - n * 24 + 4;
            const int x0 = std::max(14 + labelWidth() + 12, rightStart);
            return QRectF(x0 + i * 24, (height() - 16) / 2.0, 16, 16);
        }
        int swatchAt(const QPoint& p) const {          // -2 = miss; clicking the selected swatch again resets to default (-1)
            for (int i = 0; i < Theme::spaceTints().size(); ++i)
                if (swatch(i).adjusted(-4, -6, 4, 6).contains(p)) return i == Theme::profileTintIndex(m_id) ? -1 : i;
            return -2;
        }
        AccountPopover* m_pop; Kind m_kind; QString m_id; bool m_cur; bool m_hover = false;
    };
    friend class Row;
    QWidget* m_owner;
};

// ------------------------------------------------------------------- bar
AccountBar::AccountBar(QWidget* parent) : QWidget(parent) {
    setObjectName("AccountBar");
    setAttribute(Qt::WA_StyledBackground);
    setFixedHeight(48);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    connect(Workspace::instance(), &Workspace::profilesChanged, this, qOverload<>(&QWidget::update));
    connect(Workspace::instance(), &Workspace::currentSpaceChanged, this, qOverload<>(&QWidget::update));
    connect(Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

QRect AccountBar::plusRect() const {
    if (width() < 120) return {};                       // icons-only rail: just the avatar
    return QRect(width() - 8 - 26, (height() - 26) / 2, 26, 26);
}

void AccountBar::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    auto* ws = Workspace::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const Profile pr = ws->profile(ws->currentSpace().profileId);
    if (width() < 120) {
        const QRect card((width() - 36) / 2, (height() - 36) / 2, 36, 36);
        if (m_hover) { p.setPen(Qt::NoPen); p.setBrush(th->fill()); p.drawRoundedRect(card, 9, 9); }
        drawAvatar(p, QRectF(card.center().x() - 12 + 0.5, card.center().y() - 12 + 0.5, 24, 24), pr);
        setToolTip(pr.name);
        return;
    }
    setToolTip({});
    const QRect card = rect().adjusted(8, 5, -8, -5);
    if (m_hover) { p.setPen(Qt::NoPen); p.setBrush(th->fill()); p.drawRoundedRect(card, 9, 9); }
    drawAvatar(p, QRectF(card.left() + 6, (height() - 24) / 2.0, 24, 24), pr);
    const int tx = card.left() + 6 + 24 + 8;
    const int right = plusRect().left() - 22;
    drawProfileText(p, QRect(tx, card.top(), right - tx, card.height()), pr, false);
    th->glyph(Theme::ChevronDown, 12, th->muted()).paint(&p, QRect(right + 4, (height() - 12) / 2, 12, 12));
    if (m_hoverPlus) { p.setPen(Qt::NoPen); p.setBrush(th->fillHover()); p.drawRoundedRect(plusRect(), 7, 7); }
    th->glyph(Theme::Add, 14, th->text2()).paint(&p, QRect(plusRect().center() - QPoint(7, 7), QSize(14, 14)));
}

void AccountBar::mouseMoveEvent(QMouseEvent* e) {
    const bool hp = !plusRect().isNull() && plusRect().contains(e->pos());
    if (!m_hover || hp != m_hoverPlus) { m_hover = true; m_hoverPlus = hp; update(); }
}
void AccountBar::leaveEvent(QEvent*) { m_hover = m_hoverPlus = false; update(); }

void AccountBar::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton) return;
    if (!plusRect().isNull() && plusRect().contains(e->pos())) addProfileInteractive(this);
    else openPopover();
}

static QPointer<QWidget> g_accountPop;

void AccountBar::openPopover() {
    // Toggle: a click on the avatar while the popover is open closes it (the popup's own outside-click close fires first,
    // so a press right after it closed means "close", not "open again").
    if (g_accountPop && g_accountPop->isVisible()) { g_accountPop->close(); return; }
    if (QDateTime::currentMSecsSinceEpoch() - g_accountPopClosedAtRef() < 250) return;
    FloatCard::closeAllPopovers();                 // single instance: the profile switcher closes any other popover
    auto* pop = new AccountPopover(this);
    g_accountPop = pop;
        pop->showAbove(this);
}

void AccountBar::switchToProfile(const QString& profileId) {
    auto* ws = Workspace::instance();
    if (ws->currentSpace().profileId == profileId) return;
    QString target = Database::setting("profile.lastSpace." + profileId, QString()).toString();
    if (ws->space(target).id.isEmpty() || ws->space(target).profileId != profileId) {
        target.clear();
        for (const auto& s : ws->spaces()) if (s.profileId == profileId) { target = s.id; break; }
    }
    if (target.isEmpty()) {
        const Profile pr = ws->profile(profileId);
        target = ws->addSpace(pr.name, profileColor(pr), profileId).id;
    }
    ws->setCurrentSpace(target);
}

QString AccountBar::addProfileInteractive(QWidget* parent) {
    bool ok = false;
    const QString name = CustomModalDialog::getText(parent, tr("Add Google Account / Profile"),
                                                    tr("Name (for example Work • you@company.com)"), {}, &ok, tr("Add"));
    if (!ok || name.isEmpty()) return {};
    auto* ws = Workspace::instance();
    const Profile pr = ws->addProfile(name);          // gets its own isolated WebView2 user-data folder
    switchToProfile(pr.id);
    return pr.id;
}

} // namespace sb
