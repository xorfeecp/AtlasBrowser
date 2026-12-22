#include "ui/OnboardingDialog.h"
#include "ui/AtlasLogo.h"
#include "ui/Controls.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include "core/AdBlocker.h"
#include "model/Workspace.h"
#include "storage/Database.h"
#include <QCheckBox>
#include <functional>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <QWindow>

namespace sb {

namespace {

constexpr int kCardW = 600, kCardH = 500, kPad = 18;   // kPad = room for the soft shadow around the card
static QColor accentNow() { return Theme::instance()->accent(); }   // follows the chosen accent
const QColor kInk("#111827");
const QColor kBody("#4B5563");
const QColor kMuted("#6B7280");
const QColor kHair("#E5E7EB");

QLabel* label(const QString& text, const QFont& f, const QColor& c, QWidget* parent, bool wrap = false) {
    auto* l = new QLabel(text, parent);
    l->setFont(f);
    l->setStyleSheet(QString("color:%1;background:transparent;").arg(c.name()));
    l->setWordWrap(wrap);
    return l;
}

// Small pill with a 1.5px line icon: "Instant Tabs" etc.
QWidget* featurePill(Theme::Glyph g, const QString& text, QWidget* parent) {
    auto* b = new PillButton(Theme::instance()->glyph(g, 14, accentNow()), text, parent);
    b->setEnabled(true);
    b->setFocusPolicy(Qt::NoFocus);
    b->setAttribute(Qt::WA_TransparentForMouseEvents);
    b->setFixedHeight(30);
    b->setPadding(12);
    b->setIconSize({14, 14});
    b->setFont(Theme::instance()->uiFont(12, QFont::Medium));
    b->setColors(Theme::instance()->accentSoft().lighter(104), Theme::instance()->accentSoft().lighter(104), Theme::instance()->accentSoft().darker(106), Theme::instance()->accent().darker(130));
    return b;
}

// One clickable wireframe of a window layout: Minimalistic / Normal / Optimized.
class ModeCard : public QWidget {
public:
    ModeCard(QString id, QString title, QString sub, bool recommended, QWidget* parent)
        : QWidget(parent), m_id(std::move(id)), m_title(std::move(title)), m_sub(std::move(sub)), m_rec(recommended) {
        setCursor(Qt::PointingHandCursor);
        setFixedSize(172, 196);
        setAttribute(Qt::WA_Hover);
    }
    QString id() const { return m_id; }
    void setSelected(bool on) { m_selected = on; update(); }
    std::function<void()> onClick;

protected:
    void mousePressEvent(QMouseEvent* e) override { if (e->button() == Qt::LeftButton && onClick) onClick(); }
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
        QPainterPath path;
        path.addRoundedRect(card, 12, 12);
        p.fillPath(path, m_selected ? QColor("#F7F7FF") : underMouse() ? QColor("#FAFAFB") : QColor("#FFFFFF"));
        p.setPen(QPen(m_selected ? accentNow() : kHair, m_selected ? 1.5 : 1.0));
        p.drawPath(path);

        // wireframe: a tiny browser window
        const QRectF win(card.left() + 14, card.top() + 14, card.width() - 28, 72);
        QPainterPath wp;
        wp.addRoundedRect(win, 7, 7);
        p.fillPath(wp, QColor("#F6F7F9"));
        p.setPen(QPen(kHair, 1));
        p.drawPath(wp);
        const qreal side = m_id == "minimal" ? 0 : m_id == "normal" ? 34 : 12;
        // sidebar rows / rail icons
        p.setPen(Qt::NoPen);
        if (m_id == "normal") {
            for (int i = 0; i < 4; ++i) {
                p.setBrush(i == 0 ? QColor("#FFFFFF") : QColor("#E5E7EB"));
                p.drawRoundedRect(QRectF(win.left() + 5, win.top() + 14 + i * 13, side - 8, 8), 3, 3);
            }
        } else if (m_id == "optimized") {
            for (int i = 0; i < 4; ++i) {
                p.setBrush(i == 0 ? accentNow() : QColor("#D1D5DB"));
                p.drawEllipse(QPointF(win.left() + 7, win.top() + 18 + i * 13), 2.6, 2.6);
            }
        } else {                                     // hover edge hint
            p.setBrush(QColor(79, 70, 229, 60));
            p.drawRoundedRect(QRectF(win.left() + 2, win.top() + 30, 2.5, 26), 1.2, 1.2);
        }
        // page card
        const QRectF page(win.left() + side + 4, win.top() + 10, win.right() - (win.left() + side + 4) - 4, win.height() - 14);
        QPainterPath pp;
        pp.addRoundedRect(page, 5, 5);
        p.fillPath(pp, Qt::white);
        p.setPen(QPen(QColor("#E2E8F0"), 1));
        p.drawPath(pp);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#EEF0F4"));
        p.drawRoundedRect(QRectF(page.left() + 7, page.top() + 8, page.width() * 0.55, 6), 3, 3);
        p.drawRoundedRect(QRectF(page.left() + 7, page.top() + 20, page.width() - 14, 5), 2.5, 2.5);
        p.drawRoundedRect(QRectF(page.left() + 7, page.top() + 30, page.width() * 0.7, 5), 2.5, 2.5);
        // top bar dots
        p.setBrush(QColor("#D1D5DB"));
        for (int i = 0; i < 3; ++i) p.drawEllipse(QPointF(win.right() - 8 - i * 7, win.top() + 5.5), 1.8, 1.8);

        // text
        p.setPen(kInk);
        p.setFont(th->headerFont(14, QFont::Bold));
        p.drawText(QRectF(card.left() + 14, win.bottom() + 14, card.width() - 28, 20), Qt::AlignLeft | Qt::AlignVCenter, m_title);
        p.setPen(kMuted);
        p.setFont(th->uiFont(11));
        p.drawText(QRectF(card.left() + 14, win.bottom() + 38, card.width() - 28, 80), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, m_sub);
        if (m_rec) {
            QFont bf = th->uiFont(10, QFont::DemiBold);
            const QString t = QObject::tr("Recommended");
            const qreal w = QFontMetrics(bf).horizontalAdvance(t) + 14;
            const QRectF b(card.right() - w - 8, card.top() + 7, w, 18);
            QPainterPath bp;
            bp.addRoundedRect(b, 9, 9);
            p.fillPath(bp, accentNow());
            p.setPen(Qt::white);
            p.setFont(bf);
            p.drawText(b, Qt::AlignCenter, t);
        }
        if (m_selected) {                            // check mark, bottom-right
            const QPointF c(card.right() - 16, card.bottom() - 16);
            p.setPen(Qt::NoPen);
            p.setBrush(accentNow());
            p.drawEllipse(c, 8, 8);
            p.setPen(QPen(Qt::white, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.setBrush(Qt::NoBrush);
            QPainterPath ck;
            ck.moveTo(c + QPointF(-3.5, 0.2));
            ck.lineTo(c + QPointF(-1, 2.8));
            ck.lineTo(c + QPointF(3.6, -2.4));
            p.drawPath(ck);
        }
    }

private:
    QString m_id, m_title, m_sub;
    bool m_rec = false, m_selected = false;
};

// One bento tile on the last step.
QWidget* bento(Theme::Glyph g, const QString& title, const QString& keys, const QString& sub, QWidget* parent) {
    auto* th = Theme::instance();
    auto* w = new QWidget(parent);
    RoundedSurface::install(w, {[] { return 12.0; }, [] { return QColor("#FFFFFF"); }, [] { return kHair; }});
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(14, 12, 14, 12);
    v->setSpacing(6);
    auto* top = new QHBoxLayout;
    top->setSpacing(8);
    auto* icon = new QLabel(w);
    icon->setFixedSize(28, 28);
    icon->setAlignment(Qt::AlignCenter);
    icon->setPixmap(th->glyph(g, 16, accentNow()).pixmap(16, 16));
    icon->setStyleSheet(QString("background:%1;border-radius:8px;").arg(Theme::instance()->accentSoft().name()));
    top->addWidget(icon);
    top->addStretch(1);
    auto* chip = label(keys, th->uiFont(11, QFont::DemiBold), QColor("#374151"), w);
    chip->setStyleSheet("color:#374151;background:#F3F4F6;border:1px solid #E5E7EB;border-radius:6px;padding:2px 6px;");
    top->addWidget(chip);
    v->addLayout(top);
    v->addWidget(label(title, th->headerFont(14, QFont::Bold), kInk, w));
    v->addWidget(label(sub, th->uiFont(12), kMuted, w, true), 1);
    return w;
}

PillButton* primaryButton(const QString& text, QWidget* parent) {
    auto* b = new PillButton(text, parent);
    b->setColors(accentNow(), Theme::instance()->accent().darker(112), accentNow(), Qt::white);
    b->setFont(Theme::instance()->uiFont(13, QFont::DemiBold));
    b->setFixedHeight(34);
    b->setPadding(18);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

PillButton* quietButton(const QString& text, QWidget* parent) {
    auto* b = new PillButton(text, parent);
    b->setColors(Qt::white, QColor("#F3F4F6"), kHair, QColor("#374151"));
    b->setFont(Theme::instance()->uiFont(13, QFont::Medium));
    b->setFixedHeight(34);
    b->setPadding(16);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

} // namespace

// ============================================================================ dialog
OnboardingDialog::OnboardingDialog(const QList<Browser>& browsers, const QString& currentMode, QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    setWindowTitle(tr("Welcome to Atlas"));
    setFixedSize(kCardW + 2 * kPad, kCardH + 2 * kPad);
    auto* th = Theme::instance();

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(kPad + 22, kPad + 16, kPad + 22, kPad + 18);
    outer->setSpacing(0);

    // ---- top: 4 progress pills + Skip
    auto* top = new QHBoxLayout;
    top->setSpacing(6);
    for (int i = 0; i < 4; ++i) {
        auto* d = new QWidget(this);
        d->setFixedSize(28, 4);
        m_dots << d;
        top->addWidget(d);
    }
    top->addStretch(1);
    m_skip = new QPushButton(tr("Skip"), this);
    m_skip->setFlat(true);
    m_skip->setCursor(Qt::PointingHandCursor);
    m_skip->setFocusPolicy(Qt::NoFocus);
    m_skip->setFont(th->uiFont(12, QFont::Medium));
    m_skip->setStyleSheet("QPushButton{background:transparent;border:none;color:#6B7280;padding:4px 8px;border-radius:6px;}"
                          "QPushButton:hover{background:#F3F4F6;color:#111827;}");
    connect(m_skip, &QPushButton::clicked, this, &QDialog::accept);
    top->addWidget(m_skip);
    outer->addLayout(top);
    outer->addSpacing(10);

    // ---- pages
    m_pages = new QStackedWidget(this);
    m_pages->setStyleSheet("QStackedWidget{background:transparent;}");
    m_pages->addWidget(buildImport(browsers));       // 1 welcome + quick import
    m_pages->addWidget(buildModes(currentMode));     // 2 layout: mode, sidebar style, Space tint
    m_pages->addWidget(buildSmart());                // 3 smart features
    m_pages->addWidget(buildFeatures());             // 4 best of Atlas
    outer->addWidget(m_pages, 1);
    outer->addSpacing(12);

    // ---- footer: Back · Continue
    auto* foot = new QHBoxLayout;
    m_back = quietButton(tr("Back"), this);
    m_next = primaryButton(tr("Continue"), this);
    foot->addWidget(m_back);
    foot->addStretch(1);
    foot->addWidget(m_next);
    outer->addLayout(foot);
    connect(m_back, &QPushButton::clicked, this, [this] { goTo(m_step - 1); });
    connect(m_next, &QPushButton::clicked, this, [this] {
        if (m_step == 1 && !m_modeApplied) selectMode(m_mode, true);
        if (m_step >= 3) { accept(); return; }
        goTo(m_step + 1);
    });
    goTo(0);
}

QWidget* OnboardingDialog::buildModes(const QString& currentMode) {
    auto* th = Theme::instance();
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    v->addWidget(label(tr("Your layout"), th->headerFont(20, QFont::Bold), kInk, w));
    v->addWidget(label(tr("Pick a mode to preview it on the window behind, then fine-tune the sidebar and its tint."), th->uiFont(13), kMuted, w, true));
    v->addSpacing(10);
    auto* row = new QHBoxLayout;
    row->setSpacing(12);
    struct Def { const char* id; QString title, sub; bool rec; };
    const Def defs[] = {
        {"minimal", tr("Minimalistic"), tr("The sidebar hides away and slides in when you touch the left edge. Nothing but the page."), false},
        {"normal", tr("Normal"), tr("A familiar 248px sidebar with full tab titles and the standard controls."), false},
        {"optimized", tr("Optimized"), tr("52px icon rail, tabs sleep after 15 minutes, and the Ad & Tracker Shield is on everywhere."), true},
    };
    for (const auto& d : defs) {
        auto* c = new ModeCard(d.id, d.title, d.sub, d.rec, w);
        c->onClick = [this, id = QString(d.id)] { selectMode(id, true); };
        m_modeCards << c;
        row->addWidget(c);
    }
    v->addLayout(row);
    v->addSpacing(14);
    v->addWidget(buildStyleAndTint());
    v->addStretch(1);
    m_mode = currentMode.isEmpty() ? defaultMode() : currentMode;
    selectMode(m_mode, false);
    return w;
}

void OnboardingDialog::selectMode(const QString& mode, bool emitIt) {
    m_mode = mode;
    for (auto* c : m_modeCards) static_cast<ModeCard*>(c)->setSelected(static_cast<ModeCard*>(c)->id() == mode);
    if (m_style && mode != "minimal") m_style->setCurrentIndex(mode == "optimized" ? 1 : 0);   // keep the style row honest
    if (emitIt) { m_modeApplied = true; emit modeChosen(mode); }
}

QWidget* OnboardingDialog::buildImport(const QList<Browser>& browsers) {
    auto* th = Theme::instance();
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    {   // compact welcome header: compass badge + title
        auto* head = new QHBoxLayout;
        head->setSpacing(12);
        auto* badge = new QLabel(w);
        badge->setFixedSize(44, 44);
        QPixmap pm(88, 88);
        pm.setDevicePixelRatio(2);
        pm.fill(Qt::transparent);
        QPainter bp(&pm);
        bp.setRenderHint(QPainter::Antialiasing);
        QPainterPath c;
        c.addEllipse(QRectF(0.5, 0.5, 43, 43));
        bp.fillPath(c, Theme::instance()->accentSoft().lighter(104));
        bp.setPen(QPen(Theme::instance()->accentSoft().darker(106), 1));
        bp.drawPath(c);
        AtlasLogo::paint(bp, QRectF(9, 9, 26, 26), accentNow(), 1.6);
        bp.end();
        badge->setPixmap(pm);
        head->addWidget(badge);
        auto* tv = new QVBoxLayout;
        tv->setSpacing(2);
        tv->addWidget(label(tr("Welcome to Atlas"), th->headerFont(22, QFont::Bold), kInk, w));
        tv->addWidget(label(tr("Native C++ speed, instant tabs, and a calm workspace built around focus."), th->uiFont(13), kBody, w, true));
        head->addLayout(tv, 1);
        v->addLayout(head);
        v->addSpacing(12);
    }
    v->addWidget(label(tr("Quick import"), th->headerFont(15, QFont::Bold), kInk, w));
    v->addWidget(label(tr("Bring bookmarks, history and open tabs from the browsers on this PC, or do it later."), th->uiFont(12), kMuted, w, true));
    v->addSpacing(6);
    QString firstFound;
    for (const Browser& b : browsers) if (b.found) { firstFound = b.id; break; }
    const QString box = "QCheckBox{color:#374151;spacing:6px;font-size:12px;}QCheckBox:disabled{color:#9CA3AF;}";
    for (const Browser& b : browsers) {
        auto* card = new QWidget(w);
        RoundedSurface::install(card, {[] { return 10.0; }, [] { return QColor("#FFFFFF"); }, [] { return kHair; }});
        auto* cl = new QVBoxLayout(card);
        cl->setContentsMargins(12, 8, 12, 8);
        cl->setSpacing(4);
        auto* head = new QHBoxLayout;
        head->addWidget(label(b.name, th->headerFont(13, QFont::DemiBold), b.found ? kInk : QColor("#9CA3AF"), card));
        head->addStretch(1);
        head->addWidget(label(b.found ? tr("Found on this PC") : tr("Not found on this PC"), th->uiFont(11),
                              b.found ? QColor("#047857") : QColor("#9CA3AF"), card));
        cl->addLayout(head);
        auto* checks = new QHBoxLayout;
        checks->setSpacing(14);
        auto mk = [&](const QString& t, bool on, bool enabled, const QString& tip = {}) {
            auto* c = new QCheckBox(t, card);
            c->setStyleSheet(box);
            c->setFont(th->uiFont(12));
            c->setEnabled(b.found && enabled);
            c->setChecked(b.found && enabled && on);
            c->setToolTip(tip);
            c->setFocusPolicy(Qt::NoFocus);
            checks->addWidget(c);
            return c;
        };
        const QString chromiumTip = tr("%1 keeps these locked to itself. Export passwords as a CSV from %1 and import the "
                                       "file in Settings › Import Data.").arg(b.name);
        Row r;
        r.id = b.id;
        const bool primary = b.id == firstFound;             // the first browser found is pre-checked
        r.bookmarks = mk(tr("Bookmarks"), primary, true);
        r.history = mk(tr("History"), primary, true);
        r.passwords = mk(tr("Saved Passwords"), primary, b.passwordsAndTabs, b.passwordsAndTabs ? QString() : chromiumTip);
        r.tabs = mk(tr("Open Tabs"), primary && b.passwordsAndTabs, b.passwordsAndTabs, b.passwordsAndTabs ? QString() : chromiumTip);
        checks->addStretch(1);
        cl->addLayout(checks);
        m_rows << r;
        v->addWidget(card);
    }
    v->addSpacing(8);
    auto* actions = new QHBoxLayout;
    actions->setSpacing(8);
    m_importBtn = primaryButton(tr("Import Selected"), w);
    m_importBtn->setFixedHeight(32);
    m_laterBtn = quietButton(tr("Do It Later"), w);
    m_laterBtn->setFixedHeight(32);
    actions->addWidget(m_importBtn);
    actions->addWidget(m_laterBtn);
    actions->addStretch(1);
    v->addLayout(actions);
    v->addSpacing(6);
    m_progress = new QProgressBar(w);
    m_progress->setRange(0, 100);
    m_progress->setTextVisible(false);
    m_progress->setFixedHeight(4);
    m_progress->setStyleSheet("QProgressBar{background:#EEF0F4;border:none;border-radius:2px;}"
                              "QProgressBar::chunk{background:" + Theme::instance()->accent().name() + ";border-radius:2px;}");
    m_progress->hide();
    v->addWidget(m_progress);
    m_importStatus = label(QString(), th->uiFont(12, QFont::Medium), kBody, w, true);
    m_importStatus->hide();
    v->addWidget(m_importStatus);
    v->addStretch(1);

    bool any = false;
    for (const auto& b : browsers) any |= b.found;
    m_importBtn->setEnabled(any);
    connect(m_laterBtn, &QPushButton::clicked, this, [this] { goTo(1); });
    connect(m_importBtn, &QPushButton::clicked, this, [this] {
        const auto list = choices();
        if (list.isEmpty()) {
            m_importStatus->setText(tr("Tick at least one box, or choose Do It Later."));
            m_importStatus->show();
            return;
        }
        m_importing = true;
        m_importBtn->setEnabled(false);
        m_laterBtn->setEnabled(false);
        m_next->setEnabled(false);
        m_back->setEnabled(false);
        for (const auto& r : std::as_const(m_rows))
            for (auto* c : {r.bookmarks, r.history, r.passwords, r.tabs}) c->setEnabled(false);
        setImportProgress(tr("Starting…"), 2);
        emit importRequested(list);
    });
    return w;
}

QList<OnboardingDialog::ImportChoice> OnboardingDialog::choices() const {
    QList<ImportChoice> out;
    for (const auto& r : m_rows) {
        ImportChoice c{r.id, r.bookmarks->isChecked(), r.history->isChecked(), r.passwords->isChecked(), r.tabs->isChecked()};
        if (c.bookmarks || c.history || c.passwords || c.tabs) out << c;
    }
    return out;
}

void OnboardingDialog::setImportProgress(const QString& text, int percent) {
    m_progress->show();
    m_progress->setValue(std::clamp(percent, 0, 100));
    m_importStatus->setText(text);
    m_importStatus->show();
}

void OnboardingDialog::importFinished(int bookmarks, int passwords, const QString& note) {
    m_importing = false;
    m_progress->setValue(100);
    QString t = tr("Imported %n bookmark(s)", nullptr, bookmarks) + tr(" & %n password(s)!", nullptr, passwords);
    if (!note.isEmpty()) t += "  " + note;
    m_importStatus->setText(t);
    m_importStatus->setStyleSheet("color:#047857;background:transparent;");
    m_importStatus->show();
    m_importBtn->setText(tr("Imported"));
    m_next->setEnabled(true);
    m_back->setEnabled(true);
    m_laterBtn->hide();
}

QWidget* OnboardingDialog::buildFeatures() {
    auto* th = Theme::instance();
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    v->addWidget(label(tr("The best of Atlas"), th->headerFont(20, QFont::Bold), kInk, w));
    v->addWidget(label(tr("Four things worth knowing on day one."), th->uiFont(13), kMuted, w));
    v->addSpacing(8);
    {
        auto* pills = new QHBoxLayout;
        pills->setSpacing(8);
        pills->addWidget(featurePill(Theme::Zap, tr("< 30ms Instant Tabs"), w));
        pills->addWidget(featurePill(Theme::Shield, tr("Built-in Ad Shield"), w));
        pills->addWidget(featurePill(Theme::Leaf, tr("Ultra-Light Memory"), w));
        pills->addStretch(1);
        v->addLayout(pills);
    }
    v->addSpacing(10);
    auto* grid = new QGridLayout;
    grid->setSpacing(10);
    grid->addWidget(bento(Theme::Split, tr("Split View"), "Ctrl+Shift+V", tr("Two or three live tabs side by side in one window."), w), 0, 0);
    grid->addWidget(bento(Theme::Boost, tr("Site Boosts"), "Ctrl+Shift+H",
                          tr("Hide YouTube Shorts, block trackers, or zap any element."), w), 0, 1);
    grid->addWidget(bento(Theme::Layers, tr("Color Workspaces"), "Ctrl+1–3",
                          tr("Separate Personal, Work and Study sessions, each with its own sign-ins."), w), 1, 0);
    grid->addWidget(bento(Theme::Command, tr("Command Palette"), "Ctrl+K",
                          tr("Tabs, history, bookmarks and every action, fuzzy-searched. Ctrl+/ lists all shortcuts."), w), 1, 1);
    v->addLayout(grid, 1);
    return w;
}

// "Sidebar style" (Expanded 248px / Compact 52px) and "Space tint" swatches, under the mode cards.
QWidget* OnboardingDialog::buildStyleAndTint() {
    auto* th = Theme::instance();
    auto* w = new QWidget;
    auto* g = new QGridLayout(w);
    g->setContentsMargins(0, 0, 0, 0);
    g->setHorizontalSpacing(12);
    g->setVerticalSpacing(10);
    g->addWidget(label(tr("Sidebar style"), th->uiFont(13, QFont::DemiBold), kInk, w), 0, 0);
    m_style = new SegmentedControl({tr("Expanded · 248px"), tr("Compact · 52px icons")}, w);
    m_style->setCurrentIndex(Database::setting("ui.sidebarRail", false).toBool() ? 1 : 0);
    connect(m_style, &SegmentedControl::currentIndexChanged, this, [this](int i) { emit sidebarStyleChosen(i == 1); });
    g->addWidget(m_style, 0, 1, Qt::AlignLeft);
    g->addWidget(label(tr("Space tint"), th->uiFont(13, QFont::DemiBold), kInk, w), 1, 0);
    m_tintRow = new QWidget(w);
    auto* tl = new QHBoxLayout(m_tintRow);
    tl->setContentsMargins(0, 0, 0, 0);
    tl->setSpacing(10);
    const QString profileId = Workspace::instance()->currentSpace().profileId;
    const auto tints = Theme::spaceTints();
    const int cur = Theme::profileTintIndex(profileId);
    auto swatchStyle = [](const QString& hex, bool on) {
        return QString("QPushButton{background:%1;border:%2;border-radius:11px;}QPushButton:hover{border:2px solid #A5B4FC;}")
            .arg(hex, on ? QString("2px solid " + Theme::instance()->accent().name()) : QStringLiteral("1px solid #D1D5DB"));
    };
    for (int i = -1; i < int(tints.size()); ++i) {
        auto* b = new QPushButton(m_tintRow);
        b->setFixedSize(22, 22);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        const QString hex = i < 0 ? QStringLiteral("#FFFFFF") : QString::fromLatin1(tints[i].hex);
        b->setToolTip(i < 0 ? tr("Default (crisp white)") : QString::fromLatin1(tints[i].name));
        b->setProperty("hex", hex);
        b->setStyleSheet(swatchStyle(hex, i == cur));
        tl->addWidget(b);
        connect(b, &QPushButton::clicked, this, [this, i, b] {
            for (auto* o : m_tintRow->findChildren<QPushButton*>())
                o->setStyleSheet(QString("QPushButton{background:%1;border:%2;border-radius:11px;}QPushButton:hover{border:2px solid #A5B4FC;}")
                                     .arg(o->property("hex").toString(), o == b ? QString("2px solid " + Theme::instance()->accent().name())
                                                                               : QStringLiteral("1px solid #D1D5DB")));
            emit tintChosen(i);
        });
    }
    tl->addStretch(1);
    g->addWidget(m_tintRow, 1, 1);
    g->setColumnStretch(1, 1);
    return w;
}

// Step 3: opt in / out of the smart features. Each toggle is stored at once and applied live by the main window.
QWidget* OnboardingDialog::buildSmart() {
    auto* th = Theme::instance();
    auto* w = new QWidget;
    auto* v = new QVBoxLayout(w);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(4);
    v->addWidget(label(tr("Smart features"), th->headerFont(20, QFont::Bold), kInk, w));
    v->addWidget(label(tr("Switch on what you want. Everything here can be changed later in Settings."), th->uiFont(13), kMuted, w, true));
    v->addSpacing(10);
    struct Def { const char* key; Theme::Glyph glyph; QString title, sub; bool on; };
    const Def defs[] = {
        {"enableMiniMediaPlayer", Theme::Volume, tr("Top-Bar Mini Media Player"),
         tr("A small player for the tab that's making sound: play, pause, jump to it, or close it with x."),
         Database::setting("ui.enableMiniMediaPlayer", true).toBool()},
        {"adShield", Theme::Shield, tr("Built-in Ad & Tracker Shield"),
         tr("Blocks ads and trackers on every site. Turn it off per site from Site Boosts."), AdBlocker::instance()->enabled()},
        {"tabSleep", Theme::Leaf, tr("Smart Tab Sleeping"),
         tr("Tabs you haven't used for 15 minutes free their memory and wake instantly when clicked."),
         Database::setting("tabs.suspendMinutes", 15).toInt() > 0},
        {"tabPreviews", Theme::Layers, tr("Hover Tab Previews"),
         tr("Hover a tab to see a thumbnail, its full title and whether it's asleep."),
         Database::setting("ui.tabPreviews", true).toBool()},
    };
    for (const auto& d : defs) {
        auto* card = new QWidget(w);
        RoundedSurface::install(card, {[] { return 10.0; }, [] { return QColor("#FFFFFF"); }, [] { return kHair; }});
        auto* h = new QHBoxLayout(card);
        h->setContentsMargins(12, 9, 14, 9);
        h->setSpacing(12);
        auto* icon = new QLabel(card);
        icon->setFixedSize(28, 28);
        icon->setAlignment(Qt::AlignCenter);
        icon->setPixmap(th->glyph(d.glyph, 16, accentNow()).pixmap(16, 16));
        icon->setStyleSheet(QString("background:%1;border-radius:8px;").arg(Theme::instance()->accentSoft().name()));
        h->addWidget(icon, 0, Qt::AlignTop);
        auto* tv = new QVBoxLayout;
        tv->setSpacing(1);
        tv->addWidget(label(d.title, th->headerFont(13, QFont::DemiBold), kInk, card));
        tv->addWidget(label(d.sub, th->uiFont(12), kMuted, card, true));
        h->addLayout(tv, 1);
        auto* sw = new ToggleSwitch(card);
        sw->setChecked(d.on);
        sw->setCursor(Qt::PointingHandCursor);
        h->addWidget(sw, 0, Qt::AlignVCenter);
        connect(sw, &QAbstractButton::toggled, this, [this, key = QString::fromLatin1(d.key)](bool on) {
            if (key == "enableMiniMediaPlayer") Database::setSetting("ui.enableMiniMediaPlayer", on);
            else if (key == "tabSleep") Database::setSetting("tabs.suspendMinutes", on ? 15 : 0);
            else if (key == "tabPreviews") Database::setSetting("ui.tabPreviews", on);
            emit smartFeatureToggled(key, on);   // the shield is switched by the main window (AdBlocker)
        });
        v->addWidget(card);
    }
    v->addStretch(1);
    return w;
}

void OnboardingDialog::goTo(int step) {
    if (m_importing) return;
    step = std::clamp(step, 0, 3);
    if (step == 1 && m_step == 0 && !m_modeApplied) selectMode(m_mode, true);   // the default mode previews at once
    m_step = step;
    m_pages->setCurrentIndex(step);
    for (int i = 0; i < m_dots.size(); ++i)
        m_dots[i]->setStyleSheet(QString("background:%1;border-radius:2px;").arg(i <= step ? Theme::instance()->accent().name() : Theme::instance()->hairline().name()));
    m_back->setVisible(step > 0);
    m_skip->setVisible(step < 3);
    m_next->setText(step == 3 ? tr("Start Browsing") : tr("Continue"));
}

void OnboardingDialog::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    FloatCard::paintCard(p, QRectF(kPad, kPad, kCardW, kCardH), 12, Qt::white);
}

void OnboardingDialog::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && e->position().y() < kPad + 40 && windowHandle()) windowHandle()->startSystemMove();
}

void OnboardingDialog::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { if (!m_importing) accept(); return; }
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && m_next->isEnabled()) { m_next->click(); return; }
    QDialog::keyPressEvent(e);
}

} // namespace sb
