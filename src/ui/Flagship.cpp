#include "ui/Flagship.h"
#include "core/WebView.h"
#include "features/SiteStore.h"
#include "storage/Database.h"
#include "third_party/qrcodegen/qrcodegen.hpp"
#include "ui/Theme.h"
#include <QApplication>
#include <QClipboard>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>
#include <QResizeEvent>
#include <algorithm>
#include <utility>

namespace sb {

static QString jsString(const QString& s) {
    const QByteArray a = QJsonDocument(QJsonArray{s}).toJson(QJsonDocument::Compact);   // ["..."]
    return QString::fromUtf8(a.mid(1, a.size() - 2));
}

static QPushButton* pillButton(const QString& text, bool primary, QWidget* parent) {
    auto* th = Theme::instance();
    auto* b = new QPushButton(text, parent);
    b->setCursor(Qt::PointingHandCursor);
    b->setFocusPolicy(Qt::NoFocus);
    b->setFont(th->uiFont(12, QFont::Medium));
    b->setStyleSheet(primary
        ? QString("QPushButton{background:%1;color:white;border:none;border-radius:8px;padding:5px 12px;}"
                  "QPushButton:hover{background:%2;}QPushButton:disabled{background:%3;}").arg(th->accent().name(), th->accent().darker(112).name(), th->accentSoft().name())
        : QString("QPushButton{background:%1;color:%2;border:1px solid %3;border-radius:8px;padding:5px 12px;}"
                  "QPushButton:hover{background:%4;}QPushButton:disabled{color:%5;}")
              .arg(th->surface().name(), th->text().name(), th->hairline().name(QColor::HexArgb),
                   th->hover().name(QColor::HexArgb), th->muted().name()));
    return b;
}

// ===================================================================== Hidden Elements
HiddenElementsPopover::HiddenElementsPopover(QWidget* owner) : FloatCard(owner, 340, true) {
    auto* th = Theme::instance();
    setCardMargins(14, 12, 14, 12);
    auto* head = new QHBoxLayout;
    auto* icon = new QLabel(this);
    icon->setPixmap(th->glyph(Theme::Eye, 16, th->text()).pixmap(16, 16));
    head->addWidget(icon);
    auto* title = new QLabel(tr("Hidden Elements"), this);
    title->setFont(th->headerFont(14, QFont::DemiBold));
    head->addWidget(title, 1);
    body()->addLayout(head);
    m_sub = new QLabel(this);
    m_sub->setFont(th->uiFont(12));
    m_sub->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    body()->addWidget(m_sub);
    m_list = new QWidget(this);
    auto* ll = new QVBoxLayout(m_list);
    ll->setContentsMargins(0, 4, 0, 4);
    ll->setSpacing(4);
    body()->addWidget(m_list);
    auto* line = new QFrame(this);
    line->setFixedHeight(1);
    line->setStyleSheet(QString("background:%1;border:none;").arg(th->hairline().name(QColor::HexArgb)));
    body()->addWidget(line);
    auto* foot = new QHBoxLayout;
    m_undo = pillButton(tr("Undo Last"), false, this);
    m_undo->setIcon(th->glyph(Theme::Undo, 14, th->text2()));
    m_all = pillButton(tr("Restore All"), true, this);
    foot->addWidget(m_undo);
    foot->addStretch(1);
    foot->addWidget(m_all);
    body()->addLayout(foot);
    connect(m_undo, &QPushButton::clicked, this, [this] { emit undoLast(m_host); QTimer::singleShot(0, this, &HiddenElementsPopover::rebuild); });
    connect(m_all, &QPushButton::clicked, this, [this] { emit restoreAll(m_host); hide(); });
}

void HiddenElementsPopover::openFor(WebView* view, const QString& host, const QPoint& anchor) {
    m_view = view;
    m_host = host;
    rebuild();
    showAt(QPoint(anchor.x() - 340, anchor.y() + 6));
}

void HiddenElementsPopover::rebuild() {
    auto* th = Theme::instance();
    auto* ll = static_cast<QVBoxLayout*>(m_list->layout());
    while (auto* it = ll->takeAt(0)) { if (it->widget()) it->widget()->deleteLater(); delete it; }
    const QStringList rules = SiteStore::instance()->hideRules(m_host);
    m_sub->setText(rules.isEmpty() ? tr("Nothing is hidden on %1. Zap elements with Ctrl+Shift+H.").arg(m_host)
                                   : tr("%n element(s) hidden on %1 · hover to preview", nullptr, int(rules.size())).arg(m_host));
    m_sub->setWordWrap(true);
    for (int i = int(rules.size()) - 1; i >= 0; --i) {             // newest first
        const QString sel = rules[i];
        auto* row = new QFrame(m_list);
        row->setObjectName("HiddenRow");
        row->setProperty("selector", sel);
        row->setAttribute(Qt::WA_Hover);
        row->setStyleSheet(QString("QFrame#HiddenRow{background:%1;border:1px solid %2;border-radius:8px;}"
                                   "QFrame#HiddenRow:hover{background:%3;}")
                               .arg(th->surface().name(), th->hairline().name(QColor::HexArgb), th->hover().name(QColor::HexArgb)));
        auto* rl = new QHBoxLayout(row);
        rl->setContentsMargins(10, 6, 6, 6);
        auto* code = new QLabel(row);
        QFont mono("Cascadia Mono");
        mono.setStyleHint(QFont::Monospace);
        mono.setPixelSize(12);
        code->setFont(mono);
        code->setText(QFontMetrics(mono).elidedText(sel, Qt::ElideMiddle, 220));
        code->setToolTip(sel);
        code->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
        rl->addWidget(code, 1);
        auto* restore = pillButton(tr("Restore"), false, row);
        rl->addWidget(restore);
        connect(restore, &QPushButton::clicked, this, [this, sel] {
            preview({});
            emit restoreOne(m_host, sel);
            QTimer::singleShot(0, this, &HiddenElementsPopover::rebuild);
        });
        row->installEventFilter(this);
        ll->addWidget(row);
    }
    m_undo->setEnabled(!rules.isEmpty());
    m_all->setEnabled(!rules.isEmpty());
    adjustSize();
}

bool HiddenElementsPopover::eventFilter(QObject* o, QEvent* e) {
    if (auto* w = qobject_cast<QWidget*>(o); w && w->objectName() == "HiddenRow") {
        if (e->type() == QEvent::Enter) preview(w->property("selector").toString());
        else if (e->type() == QEvent::Leave) preview({});
    }
    return FloatCard::eventFilter(o, e);
}

// Temporarily shows the zapped element with an indigo outline (a later <style> beats the hide rule).
void HiddenElementsPopover::preview(const QString& selector) {
    if (!m_view) return;
    m_view->executeScript(QString(
        "(function(sel){var id='__sb_preview',el=document.getElementById(id);"
        "if(!sel){if(el)el.remove();return;}"
        "if(!el){el=document.createElement('style');el.id=id;(document.head||document.documentElement).appendChild(el);}"
        "el.textContent=sel+'{display:revert!important;outline:2px solid #4F46E5!important;outline-offset:2px!important;"
        "background-color:rgba(79,70,229,.08)!important}';"
        "try{var n=document.querySelector(sel);if(n&&n.scrollIntoView)n.scrollIntoView({block:'center',behavior:'smooth'});}catch(e){}"
        "})(%1)").arg(selector.isEmpty() ? QStringLiteral("''") : jsString(selector)));
}

void HiddenElementsPopover::hideEvent(QHideEvent* e) {
    preview({});
    FloatCard::hideEvent(e);
}

// ===================================================================== AI side panel
QUrl AiPanel::providerUrl(int i) {
    switch (i) {
    case 1: return QUrl("https://claude.ai/new");
    case 2: return QUrl("https://gemini.google.com/app");
    default: return QUrl("https://chatgpt.com/");
    }
}

AiPanel::AiPanel(QWidget* parent) : QWidget(parent) {
    auto* th = Theme::instance();
    setAttribute(Qt::WA_StyledBackground, false);
    setFixedWidth(std::clamp(Database::setting("ai.width", 380).toInt(), 320, 520));
    m_provider = std::clamp(Database::setting("ai.provider", 0).toInt(), 0, 2);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 0, 0, 0);       // 8px gutter between the page card and the panel (the grip lives here)
    root->setSpacing(6);
    auto* bar = new QFrame(this);
    bar->setObjectName("AiBar");
    bar->setStyleSheet(QString("QFrame#AiBar{background:%1;border:1px solid %2;border-radius:12px;}")
                           .arg(th->surface().name(), th->hairline().name(QColor::HexArgb)));
    auto* bl = new QHBoxLayout(bar);
    bl->setContentsMargins(8, 5, 5, 5);
    bl->setSpacing(4);
    auto* spark = new QLabel(bar);
    spark->setPixmap(th->glyph(Theme::Sparkle, 16, th->accent()).pixmap(16, 16));
    spark->setToolTip(tr("Atlas Intelligence: your own assistant account, loaded only while this panel is open"));
    bl->addWidget(spark);
    bl->addSpacing(2);
    const QStringList names{tr("ChatGPT"), tr("Claude"), tr("Gemini")};
    for (int i = 0; i < names.size(); ++i) {
        auto* b = new QPushButton(names[i], bar);
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setFont(th->uiFont(12, QFont::Medium));
        b->setStyleSheet(QString("QPushButton{background:transparent;color:%1;border:1px solid transparent;border-radius:13px;padding:4px 10px;}"
                                 "QPushButton:hover{background:%2;}"
                                 "QPushButton:checked{background:%3;color:%4;border:1px solid %5;}")
                             .arg(th->text2().name(), th->hover().name(QColor::HexArgb), th->canvas().name(), th->text().name(),
                                  th->hairline().name(QColor::HexArgb)));
        connect(b, &QPushButton::clicked, this, [this, i] { setProvider(i); });
        m_pills << b;
        bl->addWidget(b);
    }
    bl->addStretch(1);
    auto mk = [&](Theme::Glyph g, const QString& tip) {
        auto* b = new QToolButton(bar);
        b->setObjectName("Chrome");
        b->setIcon(th->glyph(g, 14, th->text2()));
        b->setIconSize({14, 14});
        b->setFixedSize(26, 26);
        b->setToolTip(tip);
        b->setFocusPolicy(Qt::NoFocus);
        bl->addWidget(b);
        return b;
    };
    auto* full = mk(Theme::ExternalLink, tr("Open in Full Tab"));
    auto* close = mk(Theme::Close, tr("Close AI panel (Ctrl+E)"));
    connect(full, &QToolButton::clicked, this, [this] {
        emit openInTab(m_view && !m_view->url().isEmpty() ? m_view->url() : providerUrl(m_provider));
    });
    connect(close, &QToolButton::clicked, this, &AiPanel::closeRequested);
    root->addWidget(bar);
    m_host = new QFrame(this);
    m_host->setObjectName("AiHost");
    m_host->setStyleSheet(QString("QFrame#AiHost{background:%1;border:1px solid %2;border-radius:12px;}")
                              .arg(th->surface().name(), th->hairline().name(QColor::HexArgb)));
    auto* hl = new QVBoxLayout(m_host);
    hl->setContentsMargins(1, 1, 1, 1);
    root->addWidget(m_host, 1);
    m_grip = new QWidget(this);
    m_grip->setAttribute(Qt::WA_DontCreateNativeAncestors);   // its own window, so it stays above the page beside it
    m_grip->setAttribute(Qt::WA_NativeWindow);
    m_grip->setCursor(Qt::SizeHorCursor);
    m_grip->setToolTip(tr("Drag to resize (320–520 px)"));
    m_grip->installEventFilter(this);
    for (int i = 0; i < m_pills.size(); ++i) m_pills[i]->setChecked(i == m_provider);
}

void AiPanel::paintEvent(QPaintEvent*) {}

void AiPanel::showFor(const QString& profileId) {
    if (m_view && m_profile != profileId) unload();
    m_profile = profileId;
    if (!m_view) {
        WebView::Options o;
        o.profileId = profileId;
        o.initialUrl = providerUrl(m_provider);
        m_view = new WebView(o, m_host);
        m_host->layout()->addWidget(m_view);
        m_view->navigate(o.initialUrl);
    }
    show();
    m_grip->setGeometry(0, 0, 8, height());
    m_grip->raise();
}

void AiPanel::unload() {
    if (!m_view) return;
    m_host->layout()->removeWidget(m_view);
    delete m_view.data();
}

void AiPanel::setProvider(int i) {
    m_provider = i;
    Database::setSetting("ai.provider", i);
    for (int k = 0; k < m_pills.size(); ++k) m_pills[k]->setChecked(k == i);
    if (m_view) m_view->navigate(providerUrl(i));
}

bool AiPanel::eventFilter(QObject* o, QEvent* e) {
    if (o == m_grip) {
        if (e->type() == QEvent::MouseMove && (static_cast<QMouseEvent*>(e)->buttons() & Qt::LeftButton)) {
            const int right = mapToGlobal(QPoint(width(), 0)).x();
            const int x = int(static_cast<QMouseEvent*>(e)->globalPosition().x());
            setFixedWidth(std::clamp(right - x, 320, 520));
            m_grip->setGeometry(0, 0, 8, height());
            return true;
        }
        if (e->type() == QEvent::MouseButtonRelease) { Database::setSetting("ai.width", width()); return true; }
        if (e->type() == QEvent::MouseButtonPress) return true;
    }
    return QWidget::eventFilter(o, e);
}

void AiPanel::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    m_grip->setGeometry(0, 0, 8, height());
    m_grip->raise();
}

// ===================================================================== Tip pill
void TipPill::showTip(QWidget* window, const QString& text, const QString& key) {
    if (!key.isEmpty() && Database::setting(key, false).toBool()) return;
    auto* t = new TipPill(window, text, key);
    t->adjustSize();
    const QRect g = window->frameGeometry();
    t->move(g.center().x() - t->width() / 2, g.bottom() - t->height() - 22);
    t->QWidget::show();
    t->raise();
    QTimer::singleShot(8000, t, &TipPill::fadeOut);
}

TipPill::TipPill(QWidget* window, const QString& text, const QString& key)
    : QWidget(window, Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_window(window), m_key(key) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_DeleteOnClose);
    auto* th = Theme::instance();
    auto* outer = new QHBoxLayout(this);
    outer->setContentsMargins(14, 10, 14, 16);
    auto* card = new QFrame(this);
    card->setObjectName("TipCard");
    card->setFrameShape(QFrame::NoFrame);
    FloatCard::paintCardBehind(this, card, 18);
    auto* l = new QHBoxLayout(card);
    l->setContentsMargins(14, 8, 8, 8);
    l->setSpacing(10);
    auto* ic = new QLabel(card);
    ic->setPixmap(th->glyph(Theme::Keyboard, 16, th->accent()).pixmap(16, 16));
    l->addWidget(ic);
    auto* lbl = new QLabel(text, card);
    lbl->setFont(th->uiFont(13));
    lbl->setStyleSheet(QString("color:%1;").arg(th->text().name()));
    l->addWidget(lbl);
    auto* ok = pillButton(tr("Got it"), true, card);
    l->addWidget(ok);
    connect(ok, &QPushButton::clicked, this, [this] {
        if (!m_key.isEmpty()) Database::setSetting(m_key, true);
        close();
    });
    outer->addWidget(card);
}

void TipPill::fadeOut() {
    if (!m_key.isEmpty()) Database::setSetting(m_key, true);
    auto* an = new QPropertyAnimation(this, "windowOpacity", this);
    an->setDuration(350);
    an->setStartValue(1.0);
    an->setEndValue(0.0);
    connect(an, &QPropertyAnimation::finished, this, &QWidget::close);
    an->start(QAbstractAnimation::DeleteWhenStopped);
}

// ===================================================================== Ctrl-hold badges
CtrlBadges::CtrlBadges() : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
}

static QRect badgeRect(const CtrlBadges::Badge& b) {
    const int s = 20;
    if (b.corner) return QRect(b.global.right() - s + 6, b.global.top() - 6, s, s);
    return QRect(b.global.right() - s - 10, b.global.center().y() - s / 2, s, s);
}

void CtrlBadges::showBadges(const QList<Badge>& badges) {
    m_badges = badges;
    if (badges.isEmpty()) { hide(); return; }
    QRect u;
    for (const auto& b : badges) u = u.united(badgeRect(b).adjusted(-4, -4, 4, 4));
    setGeometry(u);
    show();
    raise();
    update();
}

void CtrlBadges::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QFont f = th->uiFont(11, QFont::Bold);
    p.setFont(f);
    for (const auto& b : m_badges) {
        const QRectF r = QRectF(badgeRect(b).translated(-geometry().topLeft()));
        QPainterPath path;
        path.addRoundedRect(r, 6, 6);
        p.fillPath(path.translated(0, 1.5), QColor(15, 23, 42, 40));       // keycap shadow
        p.fillPath(path, QColor("#111827"));
        p.setPen(QPen(QColor(255, 255, 255, 40), 1));
        p.drawPath(path);
        p.setPen(Qt::white);
        p.drawText(r, Qt::AlignCenter, b.label);
    }
}

// ===================================================================== QR code
QPixmap renderQr(const QString& text, int px) {
    using qrcodegen::QrCode;
    const QrCode qr = QrCode::encodeText(text.toUtf8().constData(), QrCode::Ecc::MEDIUM);
    const int n = qr.getSize(), quiet = 2, total = n + 2 * quiet;
    const qreal dpr = 2.0;
    QPixmap pm(int(px * dpr), int(px * dpr));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::white);
    QPainter p(&pm);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#111827"));
    const qreal m = qreal(px) / total;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x)
            if (qr.getModule(x, y)) p.drawRect(QRectF((x + quiet) * m, (y + quiet) * m, m + 0.02, m + 0.02));
    return pm;
}

QrPopover::QrPopover(QWidget* owner) : FloatCard(owner, 260, true) {
    auto* th = Theme::instance();
    setCardMargins(16, 14, 16, 14);
    auto* title = new QLabel(tr("Scan to open on your phone"), this);
    title->setFont(th->headerFont(14, QFont::DemiBold));
    body()->addWidget(title);
    m_img = new QLabel(this);
    m_img->setAlignment(Qt::AlignCenter);
    m_img->setStyleSheet(QString("background:white;border:1px solid %1;border-radius:10px;padding:8px;").arg(th->hairline().name(QColor::HexArgb)));
    body()->addWidget(m_img);
    m_url = new QLabel(this);
    m_url->setFont(th->uiFont(12));
    m_url->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    body()->addWidget(m_url);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    auto* copy = pillButton(tr("Copy Image"), false, this);
    copy->setIcon(th->glyph(Theme::Copy, 14, th->text2()));
    row->addWidget(copy);
    body()->addLayout(row);
    connect(copy, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setPixmap(m_pix); emit copied(); hide(); });
}

void QrPopover::openFor(const QUrl& url, const QPoint& anchor) {
    const QString s = url.toString(QUrl::FullyEncoded);
    m_pix = renderQr(s, 200);
    m_img->setPixmap(m_pix);
    m_url->setText(QFontMetrics(m_url->font()).elidedText(url.toDisplayString(), Qt::ElideMiddle, 228));
    showAt(QPoint(anchor.x() - 130, anchor.y() + 6));
}

// ===================================================================== action pill
ActionPill::ActionPill(QWidget* owner) : FloatCard(owner, 330, false) {
    auto* th = Theme::instance();
    setAttribute(Qt::WA_ShowWithoutActivating);
    setCardMargins(14, 12, 12, 12);
    auto* head = new QHBoxLayout;
    auto* ic = new QLabel(this);
    ic->setPixmap(th->glyph(Theme::Key, 16, th->accent()).pixmap(16, 16));
    head->addWidget(ic, 0, Qt::AlignTop);
    auto* col = new QVBoxLayout;
    col->setSpacing(2);
    m_title = new QLabel(this);
    m_title->setFont(th->headerFont(13, QFont::DemiBold));
    m_text = new QLabel(this);
    m_text->setFont(th->uiFont(12));
    m_text->setWordWrap(true);
    m_text->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
    col->addWidget(m_title);
    col->addWidget(m_text);
    head->addLayout(col, 1);
    body()->addLayout(head);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    m_no = pillButton(QString(), false, this);
    m_ok = pillButton(QString(), true, this);
    row->addWidget(m_no);
    row->addWidget(m_ok);
    body()->addLayout(row);
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &QWidget::hide);
    connect(m_ok, &QPushButton::clicked, this, [this] { hide(); if (auto d = std::exchange(m_done, {})) d(true); });
    connect(m_no, &QPushButton::clicked, this, [this] { hide(); if (auto d = std::exchange(m_done, {})) d(false); });
}

void ActionPill::ask(const QRect& r, const QString& title, const QString& text, const QString& okText,
                     const QString& noText, std::function<void(bool)> done, int timeoutMs) {
    m_title->setText(title);
    m_text->setText(text);
    m_ok->setText(okText);
    m_no->setText(noText);
    m_no->setVisible(!noText.isEmpty());
    m_done = std::move(done);
    showAnchoredTopRight(r, 12);
    m_timer.start(timeoutMs);
}

} // namespace sb
