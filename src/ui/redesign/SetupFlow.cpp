#include "ui/redesign/SetupFlow.h"
#include "features/FirefoxImporter.h"
#include "features/Importers.h"
#include "perf/AdaptivePerformance.h"
#include "storage/Database.h"
#include "ui/AtlasLogo.h"
#include "ui/Controls.h"
#include "ui/Popovers.h"
#include "ui/design/Components.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace sb {

// ===================================================================== painted illustrations
// A small browser window drawn with the current tokens (used by the tour and the appearance previews).
static void paintMiniBrowser(QPainter& p, const QRectF& r, bool dark, const QColor& accent, bool withSidebar = true) {
    const QColor canvas = dark ? QColor("#14151F") : QColor("#F4F4F8");
    const QColor surface = dark ? QColor("#1D1F2C") : QColor("#FFFFFF");
    const QColor line = dark ? QColor(255, 255, 255, 30) : QColor("#E5E7EB");
    const QColor ink = dark ? QColor(255, 255, 255, 150) : QColor("#94A3B8");
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(line, 1));
    p.setBrush(canvas);
    p.drawRoundedRect(r, 8, 8);
    // window dots
    for (int i = 0; i < 3; ++i) { p.setPen(Qt::NoPen); p.setBrush(ink); p.drawEllipse(QPointF(r.left() + 10 + i * 7, r.top() + 9), 2, 2); }
    const qreal side = withSidebar ? r.width() * 0.26 : 0;
    if (withSidebar) {
        p.setBrush(accent.lighter(dark ? 100 : 165));
        p.drawRoundedRect(QRectF(r.left() + 8, r.top() + 20, side - 14, 8), 3, 3);
        for (int i = 0; i < 4; ++i) { p.setBrush(ink); p.drawRoundedRect(QRectF(r.left() + 8, r.top() + 34 + i * 11, side - 20 - (i % 2) * 8, 5), 2, 2); }
    }
    const QRectF page(r.left() + side + 4, r.top() + 18, r.width() - side - 12, r.height() - 26);
    p.setPen(QPen(line, 1));
    p.setBrush(surface);
    p.drawRoundedRect(page, 6, 6);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawRoundedRect(QRectF(page.center().x() - page.width() * 0.3, page.top() + page.height() * 0.38, page.width() * 0.6, 8), 4, 4);
    p.setBrush(accent);
    for (int i = 0; i < 4; ++i) p.drawRoundedRect(QRectF(page.center().x() - 34 + i * 18, page.top() + page.height() * 0.6, 12, 12), 3, 3);
    p.restore();
}

// ===================================================================== interactive Ctrl+K try-out
class MockPalette : public QWidget {
public:
    explicit MockPalette(QWidget* parent) : QWidget(parent) { setMinimumSize(360, 230); }
    void open() { m_open = true; m_query.clear(); update(); }
    bool isOpen() const { return m_open; }
    void type(const QString& t) { if (!m_open) return; m_query += t; update(); }
    void backspace() { if (m_open && !m_query.isEmpty()) { m_query.chop(1); update(); } }
    bool triedShortcut() const { return m_query.startsWith('@') && m_query.contains(' '); }
protected:
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        const auto& pal = th->palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(1, 1, -1, -1);
        p.setPen(QPen(pal.hairline, 1));
        p.setBrush(pal.card);
        p.drawRoundedRect(r, 12, 12);
        if (!m_open) {
            p.setPen(pal.text2);
            p.setFont(th->uiFont(14, QFont::Medium));
            p.drawText(r, Qt::AlignCenter, QObject::tr("Press  Ctrl + K  to try it"));
            return;
        }
        const QRectF field(r.left() + 12, r.top() + 12, r.width() - 24, 34);
        p.setBrush(pal.surface);
        p.setPen(QPen(pal.accent, 1.5));
        p.drawRoundedRect(field, 8, 8);
        Theme::drawGlyph(p, Theme::Search, QRectF(field.left() + 10, field.center().y() - 8, 16, 16), pal.text2);
        p.setPen(m_query.isEmpty() ? pal.muted : pal.text);
        p.setFont(th->uiFont(13));
        p.drawText(field.adjusted(34, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   m_query.isEmpty() ? QObject::tr("Try typing @gh atlas") : m_query + "|");
        struct Row { Theme::Glyph g; QString text; };
        QList<Row> rows;
        const QString q = m_query.trimmed();
        if (q.startsWith("@gh")) rows << Row{Theme::Search, QObject::tr("Search \u201C%1\u201D on GitHub").arg(q.mid(3).trimmed())};
        else if (q.startsWith("@yt")) rows << Row{Theme::Play, QObject::tr("Search \u201C%1\u201D on YouTube").arg(q.mid(3).trimmed())};
        else if (!q.isEmpty()) rows << Row{Theme::Search, QObject::tr("Search Google for \u201C%1\u201D").arg(q)};
        rows << Row{Theme::Sparkle, QObject::tr("Ask Atlas Intelligence")} << Row{Theme::Settings, QObject::tr("Open Settings")}
             << Row{Theme::Split, QObject::tr("Toggle Split Screen")} << Row{Theme::Add, QObject::tr("Create New Space")};
        qreal y = field.bottom() + 8;
        for (int i = 0; i < rows.size() && y + 30 < r.bottom(); ++i) {
            const QRectF row(r.left() + 8, y, r.width() - 16, 30);
            if (i == 0) { p.setPen(Qt::NoPen); p.setBrush(pal.accentSoft); p.drawRoundedRect(row, 7, 7); }
            Theme::drawGlyph(p, rows[i].g, QRectF(row.left() + 10, row.center().y() - 7, 14, 14), i == 0 ? pal.accent : pal.text2);
            p.setPen(pal.text);
            p.setFont(th->uiFont(13, i == 0 ? QFont::Medium : QFont::Normal));
            p.drawText(row.adjusted(34, 0, -8, 0), Qt::AlignLeft | Qt::AlignVCenter, rows[i].text);
            y += 32;
        }
    }
private:
    bool m_open = false;
    QString m_query;
};

// ===================================================================== flow
static QWidget* hdr(QWidget* parent, const QString& title, const QString& sub, bool center = true) {
    auto* w = new QWidget(parent);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(6);
    auto* t = ui::heading(title, 2, w);
    auto* s = ui::body(sub, w, true);
    if (center) { t->setAlignment(Qt::AlignHCenter); s->setAlignment(Qt::AlignHCenter); }
    l->addWidget(t);
    l->addWidget(s);
    return w;
}

SetupFlow::SetupFlow(Purpose purpose, QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_purpose(purpose) {
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    setWindowTitle(tr("Atlas Setup"));
    m_edition = purpose == Purpose::ReplayTour ? EditionManager::instance()->edition()
                                               : EditionPolicy::recommended(AdaptivePerformance::instance()->hardware().totalRamMb,
                                                                            AdaptivePerformance::instance()->hardware().cores);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 20, 24, 32);
    m_card = new QWidget(this);
    m_card->setFixedSize(860, 580);
    auto* cl = new QVBoxLayout(m_card);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(0);

    // caption: logo, "Atlas Setup — Tour (1/2)", close
    auto* cap = new QWidget(m_card);
    cap->setFixedHeight(44);
    auto* capl = new QHBoxLayout(cap);
    capl->setContentsMargins(16, 0, 8, 0);
    auto* logo = new QLabel(cap);
    QPixmap lp(36, 36);
    lp.setDevicePixelRatio(2);
    lp.fill(Qt::transparent);
    { QPainter p(&lp); p.setRenderHint(QPainter::Antialiasing); AtlasLogo::paint(p, QRectF(1, 1, 16, 16), Theme::instance()->accent(), 1.9); }
    logo->setPixmap(lp);
    capl->addWidget(logo);
    m_caption = new QLabel(cap);
    m_caption->setFont(Theme::instance()->uiFont(12, QFont::Medium));
    capl->addWidget(m_caption);
    capl->addStretch(1);
    auto* x = new QToolButton(cap);
    x->setObjectName("Chrome");
    x->setIcon(Theme::instance()->glyph(Theme::Close, 14));
    x->setFixedSize(30, 30);
    x->setToolTip(tr("Close (Atlas keeps the recommended settings)"));
    connect(x, &QToolButton::clicked, this, &SetupFlow::finish);
    capl->addWidget(x);
    cl->addWidget(cap);

    m_pages = new QStackedWidget(m_card);
    m_pages->addWidget(pageWelcome());
    m_pages->addWidget(pageTourWorkspace());
    m_pages->addWidget(pageTourPalette());
    m_pages->addWidget(pageMode());
    m_pages->addWidget(pageAppearance());
    m_pages->addWidget(pagePersonalise());
    cl->addWidget(m_pages, 1);

    // footer: Back | dots | Skip | Next
    auto* foot = new QWidget(m_card);
    foot->setFixedHeight(68);
    auto* fl = new QHBoxLayout(foot);
    fl->setContentsMargins(28, 10, 28, 18);
    m_back = ui::secondary(tr("Back"), foot);
    m_back->setIcon(Theme::instance()->glyph(Theme::Back, 14));
    fl->addWidget(m_back);
    fl->addStretch(1);
    m_dotsBox = new QWidget(foot);
    m_dotsBox->setFixedSize(80, 10);
    m_dotsBox->installEventFilter(this);
    fl->addWidget(m_dotsBox);
    fl->addStretch(1);
    m_skip = ui::ghost(tr("Skip tour"), foot);
    fl->addWidget(m_skip);
    m_next = ui::primary(tr("Next"), foot);
    m_next->setLayoutDirection(Qt::RightToLeft);
    m_next->setIcon(Theme::instance()->glyph(Theme::Forward, 14, Theme::instance()->palette().accentText));
    m_next->setMinimumWidth(120);
    fl->addWidget(m_next);
    cl->addWidget(foot);
    connect(m_back, &QPushButton::clicked, this, &SetupFlow::back);
    connect(m_next, &QPushButton::clicked, this, &SetupFlow::next);
    connect(m_skip, &QPushButton::clicked, this, [this] { goTo(m_purpose == Purpose::ReplayTour ? Count : Mode); });

    outer->addWidget(m_card);
    FloatCard::paintCardBehind(this, m_card, Theme::instance()->metrics().radiusXl);
    goTo(Welcome);
}

QWidget* SetupFlow::pageWelcome() {
    auto* w = new QWidget(this);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(60, 18, 60, 0);
    l->setSpacing(10);
    l->addStretch(1);
    auto* mark = new QLabel(w);
    QPixmap pm(144, 144);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        AtlasLogo::paint(p, QRectF(4, 4, 64, 64), Theme::instance()->accent(), 1.6);
    }
    mark->setPixmap(pm);
    l->addWidget(mark, 0, Qt::AlignHCenter);
    l->addWidget(hdr(w, m_purpose == Purpose::ReplayTour ? tr("Welcome back to Atlas") : tr("Welcome to Atlas"),
                     tr("A fast, private and productive browser designed to fit the way you work.")));
    auto* feats = new QHBoxLayout;
    feats->setSpacing(36);
    feats->addStretch(1);
    const QList<QPair<Theme::Glyph, QString>> f{{Theme::Zap, tr("Fast & lightweight")}, {Theme::Layers, tr("Organised workspaces")},
                                                 {Theme::Shield, tr("Private & secure")}};
    for (const auto& [g, t] : f) {
        auto* col = new QVBoxLayout;
        auto* ic = new QLabel(w);
        ic->setPixmap(ui::glyphBadge(g, 40, Theme::instance()->accent()));
        col->addWidget(ic, 0, Qt::AlignHCenter);
        auto* lbl = new QLabel(t, w);
        lbl->setFont(Theme::instance()->uiFont(13, QFont::Medium));
        col->addWidget(lbl, 0, Qt::AlignHCenter);
        feats->addLayout(col);
    }
    feats->addStretch(1);
    l->addSpacing(10);
    l->addLayout(feats);
    // Optional: bring bookmarks + history from another browser (imported once the window is open).
    if (m_purpose == Purpose::FirstRun) {
        struct B { QString id, name; bool found; };
        const QList<B> browsers{{"chrome", "Chrome", BrowserImporter::available(BrowserImporter::Chrome)},
                                {"edge", "Edge", BrowserImporter::available(BrowserImporter::Edge)},
                                {"firefox", "Firefox", FirefoxImporter::detect().found}};
        auto* imp = new QHBoxLayout;
        imp->addStretch(1);
        bool any = false;
        for (const auto& b : browsers) {
            if (!b.found) continue;
            any = true;
            auto* cb = new QCheckBox(tr("Import bookmarks and history from %1").arg(b.name), w);
            cb->setProperty("browser", b.id);
            m_importBoxes << cb;
            imp->addWidget(cb);
        }
        imp->addStretch(1);
        if (any) { l->addSpacing(14); l->addLayout(imp); }
    }
    l->addStretch(2);
    return w;
}

QWidget* SetupFlow::pageTourWorkspace() {
    auto* w = new QWidget(this);
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(56, 24, 56, 0);
    l->setSpacing(32);
    auto* left = new QVBoxLayout;
    left->addStretch(1);
    left->addWidget(ui::heading(tr("Meet your workspace"), 1, w));
    left->addWidget(ui::body(tr("Keep tabs, Spaces and profiles organised for study, work and everything else."), w, true));
    left->addSpacing(12);
    const QList<QPair<Theme::Glyph, QString>> rows{
        {Theme::Layers, tr("Spaces organise what you're doing: Study, Work, Personal.")},
        {Theme::User, tr("Profiles keep identities apart: their own cookies, sign-ins and history.")},
        {Theme::Split, tr("Split the screen to read and write side by side.")},
        {Theme::Command, tr("Ctrl+K finds tabs, settings and commands instantly.")}};
    for (const auto& [g, t] : rows) {
        auto* r = new QHBoxLayout;
        r->setSpacing(10);
        auto* ic = new QLabel(w);
        ic->setPixmap(ui::glyphBadge(g, 28, Theme::instance()->accent()));
        r->addWidget(ic, 0, Qt::AlignTop);
        r->addWidget(ui::body(t, w), 1);
        left->addLayout(r);
    }
    left->addStretch(2);
    l->addLayout(left, 5);
    auto* art = new QLabel(w);
    QPixmap pm(2 * 330, 2 * 250);
    pm.setDevicePixelRatio(2);
    pm.fill(Qt::transparent);
    {
        QPainter p(&pm);
        paintMiniBrowser(p, QRectF(4, 4, 322, 242), Theme::instance()->dark(), Theme::instance()->accent());
        p.setRenderHint(QPainter::Antialiasing);
        p.setFont(Theme::instance()->uiFont(10, QFont::DemiBold));
        p.setPen(Theme::instance()->dark() ? QColor("#E5E7EB") : QColor("#334155"));
        const QStringList spaces{tr("Study"), tr("Work"), tr("Personal")};
        for (int i = 0; i < 3; ++i) p.drawText(QRectF(14, 64 + i * 22, 70, 16), Qt::AlignLeft | Qt::AlignVCenter, spaces[i]);
    }
    art->setPixmap(pm);
    l->addWidget(art, 4, Qt::AlignVCenter);
    return w;
}

QWidget* SetupFlow::pageTourPalette() {
    auto* w = new QWidget(this);
    auto* l = new QHBoxLayout(w);
    l->setContentsMargins(56, 24, 56, 0);
    l->setSpacing(32);
    auto* left = new QVBoxLayout;
    left->addStretch(1);
    left->addWidget(ui::heading(tr("Do more, right from Atlas"), 1, w));
    left->addWidget(ui::body(tr("One shortcut reaches everything: search, settings, Spaces, split view and Atlas Intelligence."), w, true));
    left->addSpacing(12);
    m_paletteHint = ui::body(tr("Try it now: press Ctrl+K, then type @gh atlas or @yt lofi. Plain words search Google."), w);
    left->addWidget(m_paletteHint);
    left->addStretch(2);
    l->addLayout(left, 5);
    m_mock = new MockPalette(w);
    l->addWidget(m_mock, 5, Qt::AlignVCenter);
    return w;
}

QWidget* SetupFlow::pageMode() {
    auto* w = new QWidget(this);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(40, 10, 40, 0);
    l->setSpacing(12);
    l->addWidget(hdr(w, tr("Choose your Atlas experience"),
                     tr("Three free modes for different needs. You can change it later in Settings (Atlas restarts to switch).")));
    auto* row = new QHBoxLayout;
    row->setSpacing(14);
    auto* group = new QButtonGroup(w);
    struct M { Edition e; Theme::Glyph g; QString name, sub; QStringList bullets; QString tradeoff; };
    const QList<M> modes{
        {Edition::Minimal, Theme::Leaf, tr("Atlas Minimal"), tr("For low-end PCs and anyone who wants the page and nothing else."),
         {tr("Ultra-minimal and fast"), tr("Lowest resource use"), tr("Maximum page space"), tr("All core tools kept")},
         tr("Fewer visual options")},
        {Edition::Balanced, Theme::Layers, tr("Atlas Balanced"), tr("For most people: a complete everyday productivity browser."),
         {tr("Productivity dashboard"), tr("Curated themes"), tr("Collections, tags, sessions"), tr("Balanced performance")},
         tr("Recommended")},
        {Edition::Premium, Theme::Crown, tr("Atlas Premium"), tr("For power users who want to tune every detail."),
         {tr("Full theme customisation"), tr("Widgets and workflows"), tr("Shortcut editor, diagnostics"), tr("Advanced privacy tools")},
         tr("Uses the most resources")}};
    for (const M& m : modes) {
        auto* c = new OptionCard(w);
        c->setIcon(m.g);
        c->setTitle(m.name);
        c->setSubtitle(m.sub);
        c->setBullets(m.bullets);
        c->setFooter(m.e == Edition::Balanced ? QString() : tr("Trade-off: %1").arg(m.tradeoff));
        if (m.e == Edition::Balanced) c->setBadge(tr("Recommended"));
        c->setMinimumHeight(300);
        c->setChecked(m.e == m_edition);
        group->addButton(c, int(m.e));
        m_modeCards << c;
        row->addWidget(c);
    }
    connect(group, &QButtonGroup::idClicked, this, [this](int id) { m_edition = Edition(id); refreshModeNote(); });
    l->addLayout(row);
    // Hardware note: "Your PC has 8 GB of RAM and 4 cores ..." with an extra caution if the choice may feel slow.
    auto* noteCard = ui::card(w, true);
    auto* nl = new QHBoxLayout(noteCard);
    nl->setContentsMargins(14, 10, 14, 10);
    auto* ic = new QLabel(noteCard);
    ic->setPixmap(ui::glyphBadge(Theme::Monitor, 30, Theme::instance()->accent()));
    nl->addWidget(ic);
    m_modeNote = ui::body(QString(), noteCard);
    nl->addWidget(m_modeNote, 1);
    l->addWidget(noteCard);
    refreshModeNote();
    return w;
}

void SetupFlow::refreshModeNote() {
    if (!m_modeNote) return;
    const auto hw = AdaptivePerformance::instance()->hardware();
    const Edition rec = EditionPolicy::recommended(hw.totalRamMb, hw.cores);
    QString t = tr("We recommend %1. This PC has %2 GB of memory and %3 processor threads.")
                    .arg(EditionPolicy::displayName(rec)).arg(QString::number(hw.totalRamMb / 1024.0, 'f', 0)).arg(hw.cores);
    const QString caution = EditionPolicy::recommendationReason(hw.totalRamMb, hw.cores, m_edition);
    if (!caution.isEmpty()) t += "\n" + caution;
    m_modeNote->setText(t);
}

QWidget* SetupFlow::pageAppearance() {
    auto* w = new QWidget(this);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(70, 14, 70, 0);
    l->setSpacing(18);
    l->addWidget(hdr(w, tr("Choose your appearance"), tr("You can change this later in Settings.")));
    auto* row = new QHBoxLayout;
    row->setSpacing(16);
    auto* group = new QButtonGroup(w);
    struct A { Theme::Mode m; Theme::Glyph g; QString name, sub; };
    const QList<A> list{{Theme::Mode::System, Theme::Monitor, tr("System"), tr("Follows your Windows appearance")},
                        {Theme::Mode::Light, Theme::Sun, tr("Light"), tr("A clean, bright interface")},
                        {Theme::Mode::Dark, Theme::Moon, tr("Dark"), tr("A focused, low-light look")}};
    for (const A& a : list) {
        auto* c = new OptionCard(w);
        c->setIcon(a.g);
        c->setTitle(a.name);
        c->setSubtitle(a.sub);
        const QColor acc = Theme::instance()->accent();
        const Theme::Mode mode = a.m;
        c->setPreview([acc, mode](QPainter& p, const QRectF& r) {
            if (mode == Theme::Mode::System) {
                p.save();
                p.setClipRect(QRectF(r.left(), r.top(), r.width() / 2, r.height()));
                paintMiniBrowser(p, r, false, acc, false);
                p.setClipRect(QRectF(r.center().x(), r.top(), r.width() / 2, r.height()));
                paintMiniBrowser(p, r, true, acc, false);
                p.restore();
            } else {
                paintMiniBrowser(p, r, mode == Theme::Mode::Dark, acc, false);
            }
        });
        c->setMinimumHeight(250);
        c->setChecked(a.m == m_appearance);
        group->addButton(c, int(a.m));
        m_appearanceCards << c;
        row->addWidget(c);
    }
    connect(group, &QButtonGroup::idClicked, this, [this](int id) {
        m_appearance = Theme::Mode(id);
        Theme::instance()->setMode(m_appearance);       // live preview
    });
    l->addLayout(row);
    l->addStretch(1);
    return w;
}

QWidget* SetupFlow::pagePersonalise() {
    auto* w = new QWidget(this);
    auto* l = new QVBoxLayout(w);
    l->setContentsMargins(56, 10, 56, 0);
    l->setSpacing(12);
    l->addWidget(hdr(w, tr("Personalise Atlas Premium"), tr("Optional. Everything here is also in Settings.")));
    // Theme preset
    auto* presets = new QHBoxLayout;
    presets->setSpacing(8);
    auto* pg = new QButtonGroup(w);
    for (const auto& pr : Theme::presets()) {
        auto* b = new QPushButton(pr.name, w);
        b->setObjectName("Chip");
        b->setCheckable(true);
        b->setChecked(pr.id == m_preset);
        QPixmap sw(28, 28);
        sw.setDevicePixelRatio(2);
        sw.fill(Qt::transparent);
        { QPainter p(&sw); p.setRenderHint(QPainter::Antialiasing); p.setPen(Qt::NoPen); p.setBrush(QColor(pr.light[5])); p.drawEllipse(QRectF(1, 1, 12, 12)); }
        b->setIcon(QIcon(sw));
        const QString id = pr.id;
        connect(b, &QPushButton::clicked, this, [this, id] { m_preset = id; });
        pg->addButton(b);
        presets->addWidget(b);
    }
    presets->addStretch(1);
    l->addWidget(ui::caption(tr("Theme"), w));
    l->addLayout(presets);
    // Accent
    auto* accents = new QHBoxLayout;
    accents->setSpacing(8);
    auto* ag = new QButtonGroup(w);
    for (const auto& [name, hex] : Theme::accentChoices()) {
        auto* b = new QPushButton(w);
        b->setCheckable(true);
        b->setFixedSize(26, 26);
        b->setToolTip(name);
        b->setCursor(Qt::PointingHandCursor);
        b->setStyleSheet(QString("QPushButton{background:%1;border-radius:13px;border:2px solid transparent;}"
                                 "QPushButton:checked{border:2px solid %2;}").arg(hex, Theme::instance()->text().name()));
        const QString h = hex;
        connect(b, &QPushButton::clicked, this, [this, h] { m_accent = h; });
        ag->addButton(b);
        accents->addWidget(b);
    }
    accents->addStretch(1);
    l->addWidget(ui::caption(tr("Accent colour"), w));
    l->addLayout(accents);
    // Tabs
    auto* tabs = new SegmentedControl({tr("Tabs on the side"), tr("Tabs on top")}, w);
    tabs->setCurrentIndex(m_topTabs ? 1 : 0);
    connect(tabs, &SegmentedControl::currentIndexChanged, this, [this](int i) { m_topTabs = i == 1; });
    l->addWidget(ui::caption(tr("Tab position"), w));
    l->addWidget(tabs, 0, Qt::AlignLeft);
    // New Tab layout
    auto* ntp = new SegmentedControl({tr("Standard"), tr("Centred"), tr("Minimal")}, w);
    connect(ntp, &SegmentedControl::currentIndexChanged, this, [this](int i) {
        m_ntpLayout = i == 0 ? "standard" : i == 1 ? "centered" : "minimal";
    });
    l->addWidget(ui::caption(tr("New Tab layout"), w));
    l->addWidget(ntp, 0, Qt::AlignLeft);
    l->addStretch(1);
    return w;
}

void SetupFlow::goTo(int page) {
    if (page >= Count || (page == Personalise && m_edition != Edition::Premium)) { finish(); return; }
    if (m_purpose == Purpose::ReplayTour && page >= Mode) { finish(); return; }   // replay: tour only
    m_page = page;
    m_pages->setCurrentIndex(page);
    updateChrome();
    if (page == TourPalette) setFocus();
}

void SetupFlow::next() {
    if (m_page == Welcome)
        for (QCheckBox* cb : m_importBoxes)
            if (cb->isChecked()) {
                OnboardingDialog::ImportChoice c;
                c.browserId = cb->property("browser").toString();
                c.bookmarks = c.history = true;
                m_imports << c;
            }
    goTo(m_page + 1);
}

void SetupFlow::back() { if (m_page > 0) goTo(m_page - 1); }

void SetupFlow::updateChrome() {
    const bool tour = m_page == TourWorkspace || m_page == TourPalette;
    QString cap = tr("Atlas Setup");
    if (tour) cap += QStringLiteral(" \u2014 ") + tr("Tour (%1/2)").arg(m_page == TourWorkspace ? 1 : 2);
    else if (m_page == Mode) cap += QStringLiteral(" \u2014 ") + tr("Choose a mode");
    else if (m_page == Appearance) cap += QStringLiteral(" \u2014 ") + tr("Appearance");
    else if (m_page == Personalise) cap += QStringLiteral(" \u2014 ") + tr("Personalise");
    m_caption->setText(cap);
    m_back->setVisible(m_page > 0);
    m_skip->setVisible(m_page < Mode);
    m_skip->setText(m_page == Welcome ? tr("Skip") : tr("Skip tour"));
    const bool last = (m_page == Appearance && m_edition != Edition::Premium) || m_page == Personalise
                      || (m_purpose == Purpose::ReplayTour && m_page == TourPalette);
    m_next->setText(m_page == Welcome ? tr("Get started") : last ? tr("Start browsing") : m_page == Mode ? tr("Continue") : tr("Next"));
    m_dotsBox->update();
}

void SetupFlow::finish() {
    accept();
}

void SetupFlow::paintEvent(QPaintEvent* e) {
    QDialog::paintEvent(e);
    // progress dots (drawn here, positioned over m_dotsBox)
    if (!m_dotsBox) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPoint o = m_dotsBox->mapTo(this, QPoint(0, 0));
    const int n = m_purpose == Purpose::ReplayTour ? 3 : m_edition == Edition::Premium ? 6 : 5;
    for (int i = 0; i < n; ++i) {
        const bool on = i == m_page;
        p.setPen(Qt::NoPen);
        p.setBrush(on ? Theme::instance()->accent() : Theme::instance()->palette().track);
        p.drawRoundedRect(QRectF(o.x() + i * 13, o.y() + 2, on ? 16 : 7, 7), 3.5, 3.5);
    }
}

void SetupFlow::keyPressEvent(QKeyEvent* e) {
    if (m_page == TourPalette && m_mock) {
        if (e->key() == Qt::Key_K && (e->modifiers() & Qt::ControlModifier)) {
            m_mock->open();
            m_paletteHint->setText(tr("That's the command palette. Now type @gh atlas or @yt lofi."));
            return;
        }
        if (m_mock->isOpen()) {
            if (e->key() == Qt::Key_Backspace) { m_mock->backspace(); return; }
            if (e->key() == Qt::Key_Escape) { m_mock->update(); return; }
            if (!e->text().isEmpty() && e->text().at(0).isPrint()) {
                m_mock->type(e->text());
                if (m_mock->triedShortcut())
                    m_paletteHint->setText(tr("Exactly. Enter runs the first result; Ctrl+K works on any page in Atlas."));
                return;
            }
        }
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { next(); return; }
    if (e->key() == Qt::Key_Escape) { finish(); return; }
    QDialog::keyPressEvent(e);
}

void SetupFlow::mousePressEvent(QMouseEvent* e) { m_drag = e->globalPosition().toPoint() - frameGeometry().topLeft(); }
void SetupFlow::mouseMoveEvent(QMouseEvent* e) { if (e->buttons() & Qt::LeftButton) move(e->globalPosition().toPoint() - m_drag); }

QList<OnboardingDialog::ImportChoice> SetupFlow::runFirstRun() {
    SetupFlow flow(Purpose::FirstRun);
    if (QScreen* sc = QGuiApplication::primaryScreen()) {
        flow.adjustSize();
        flow.move(sc->availableGeometry().center() - QPoint(flow.width() / 2, flow.height() / 2));
    }
    flow.exec();
    auto* em = EditionManager::instance();
    em->chooseInitial(flow.m_edition);
    Theme::instance()->setMode(flow.m_appearance);
    if (flow.m_edition == Edition::Premium) {
        Database::setSetting("appearance.preset", flow.m_preset);
        if (!flow.m_accent.isEmpty()) Database::setSetting("appearance.accent", flow.m_accent);
        Database::setSetting("ui.topTabs", flow.m_topTabs);
        Database::setSetting("ntp.layout", flow.m_ntpLayout);
    }
    if (em->is(Edition::Minimal)) {
        const auto hw = AdaptivePerformance::instance()->hardware();
        em->setMinimalLean(hw.totalRamMb > 0 && hw.totalRamMb <= 4600);     // 4 GB PCs start in Lean
    }
    Database::setSetting("hasCompletedOnboarding", true);
    Database::setSetting("onboard.done", true);
    Theme::instance()->init();          // fonts and tokens for the chosen edition
    return flow.m_imports;
}

} // namespace sb
