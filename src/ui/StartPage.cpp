#include "ui/StartPage.h"
#include "features/FaviconCache.h"
#include "features/Search.h"
#include "model/Workspace.h"
#include "ui/Theme.h"
#include "ui/Controls.h"
#include <QAbstractButton>
#include <QApplication>
#include <QVariantAnimation>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include "storage/Database.h"
#include "app/Edition.h"
#include "ui/design/Components.h"
#include <QCheckBox>
#include <QDateTime>
#include <QTimer>
#include <algorithm>
#include "ui/AtlasLogo.h"

namespace sb {

// Antialiased 999px pill in the shared tokens (white fill, #F3F4F6 hover, #E5E7EB hairline); `selected` = filled.
static void stylePill(QPushButton* b, bool selected) {
    auto* th = Theme::instance();
    if (auto* pb = qobject_cast<PillButton*>(b)) {
        pb->setColors(selected ? th->fill() : th->surface(), th->fill(), th->hairline(), selected ? th->text() : th->text2());
        pb->update();
    }
}

static QColor mix(const QColor& a, const QColor& b, qreal t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t, a.alphaF() + (b.alphaF() - a.alphaF()) * t);
}

// A favourite site on the New Tab page: a 92 px white card with the site's icon and its name inside. Painted
// in one widget (no style sheet), lifts a little on hover.
class SiteTile : public QAbstractButton {
public:
    SiteTile(const QString& title, const QString& url, QWidget* parent) : QAbstractButton(parent), m_url(url) {
        setText(title);
        setToolTip(url);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::NoFocus);
        setFixedSize(kTile, kTile);
        m_icon = FaviconCache::instance()->icon(QUrl(url), 32);
        m_anim.setDuration(Theme::instance()->motion(140));
        m_anim.setEasingCurve(QEasingCurve::OutCubic);
        connect(&m_anim, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { m_hp = v.toReal(); update(); });
    }
    static constexpr int kTile = 92;     // a white card with the site's icon and its name inside, as on the Mac
    QString url() const { return m_url; }
protected:
    void enterEvent(QEnterEvent* e) override { animateTo(1); QAbstractButton::enterEvent(e); }
    void leaveEvent(QEvent* e) override { animateTo(0); QAbstractButton::leaveEvent(e); }
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF card = QRectF(rect()).adjusted(4, 3 - 1.5 * m_hp, -4, -5 - 1.5 * m_hp);
        QPainterPath path;
        path.addRoundedRect(card, 18, 18);
        if (!th->dark()) {
            p.fillPath(path.translated(0, 2 + m_hp), QColor(15, 23, 42, int(8 + 8 * m_hp)));
            p.fillPath(path.translated(0, 0.5), QColor(15, 23, 42, 8));
        }
        QColor fill = th->dark() ? th->surface().lighter(112 + int(12 * m_hp)) : th->surface();
        p.fillPath(path, fill);
        QColor edge = th->hairline();
        if (!th->dark()) edge.setAlpha(170);
        p.setPen(QPen(edge, 1));
        p.drawPath(path);
        const int iconY = int(card.top()) + 16;
        if (th->dark()) {
            // Many site icons are drawn black (GitHub, Notion, X): on a dark card they sit on a light square, as app
            // icons do, so every one stays visible.
            QPainterPath chip;
            chip.addRoundedRect(QRectF(card.center().x() - 19, iconY - 4, 38, 38), 10, 10);
            p.fillPath(chip, QColor(244, 246, 250));
        }
        m_icon.paint(&p, QRect(int(card.center().x()) - 15, iconY, 30, 30));
        p.setFont(th->uiFont(12, QFont::Medium));
        p.setPen(m_hp > 0.5 ? th->text() : th->text2());
        const QFontMetrics fm(p.font());
        p.drawText(QRect(int(card.left()) + 4, iconY + 39, int(card.width()) - 8, fm.height() + 2), Qt::AlignHCenter | Qt::AlignTop,
                   fm.elidedText(text(), Qt::ElideRight, int(card.width()) - 10));
    }
private:
    void animateTo(qreal t) { m_anim.stop(); m_anim.setStartValue(m_hp); m_anim.setEndValue(t); m_anim.start(); }
    QString m_url;
    QIcon m_icon;
    qreal m_hp = 0;
    QVariantAnimation m_anim;
};

// The Atlas name, large: the compass mark in the accent colour beside the word, centred.
class BrandHero : public QWidget {
public:
    explicit BrandHero(QWidget* parent) : QWidget(parent) {
        setFixedHeight(64);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    void setCompact(bool c) { if (c != m_compact) { m_compact = c; setFixedHeight(c ? 48 : 64); update(); } }
protected:
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int mark = m_compact ? 36 : 50, px = m_compact ? 34 : 46, gap = m_compact ? 12 : 16;
        const QFont f = th->headerFont(px, QFont::DemiBold);
        const int tw = QFontMetrics(f).horizontalAdvance(QStringLiteral("Atlas"));
        const int total = mark + gap + tw;
        const int x0 = (width() - total) / 2;
        AtlasLogo::paint(p, QRectF(x0, (height() - mark) / 2.0, mark, mark), th->accent(), 1.7);
        p.setFont(f);
        p.setPen(th->text());
        p.drawText(QRect(x0 + mark + gap, 0, tw + 4, height()), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Atlas"));
    }
private:
    bool m_compact = false;
};

StartPage::StartPage(QWidget* parent) : QWidget(parent) {
    setObjectName("StartPage");
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::NoFocus);
    auto* th = Theme::instance();
    setAcceptDrops(true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 14, 24, 14);
    // "Custom Wallpaper" pill, top centre
    // Customise (wallpaper): a quiet icon in the top-right corner instead of a pill in the middle of the page.
    auto* top = new QHBoxLayout;
    top->addStretch(1);
    m_wallBtn = new PillButton(this);
    m_wallBtn->setFixedSize(30, 30);
    m_wallBtn->setIcon(th->glyph(Theme::Image, 15, th->muted()));
    m_wallBtn->setIconSize({15, 15});
    m_wallBtn->setToolTip(tr("Wallpaper for new tabs"));
    m_wallBtn->setCursor(Qt::PointingHandCursor);
    m_wallBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_wallBtn, &QPushButton::clicked, this, &StartPage::chooseWall);
    top->addWidget(m_wallBtn);
    outer->addLayout(top);
    outer->addStretch(5);
    m_col = new QWidget(this);
    m_col->setMaximumWidth(640);
    auto* col = new QVBoxLayout(m_col);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(22);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(m_col, 100);
    row->addStretch(1);
    outer->addLayout(row);
    outer->addStretch(6);
    m_footer = new QLabel(tr("Press Ctrl+K to search  •  Drag any image here to set wallpaper  •  Atlas"), this);
    m_footer->setAlignment(Qt::AlignCenter);
    outer->addWidget(m_footer);
    m_footer->hide();          // the placeholder and Ctrl+K say the same, quieter

    const bool dashboard = EditionManager::instance()->allows(Feature::DashboardNewTab);
    if (dashboard) {                                   // Balanced / Premium: the time and date in the top-right corner
        m_clock = new QLabel(this);
        m_clock->setAlignment(Qt::AlignRight | Qt::AlignTop);
        m_clock->setTextFormat(Qt::RichText);
        m_clock->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
    m_hero = new BrandHero(m_col);
    col->addWidget(m_hero);
    m_title = new QLabel(dashboard ? greeting() : tr("A faster, more focused web"), m_col);
    m_title->setAlignment(Qt::AlignCenter);
    col->addWidget(m_title);
    col->addSpacing(-10);                              // the line under the name belongs to it

    // search field
    m_field = new QFrame(m_col);
    m_field->setObjectName("StartField");
    m_field->setFrameShape(QFrame::NoFrame);
    m_field->setFixedHeight(60);                       // 52px card + room for its soft shadow
    m_field->setProperty("fp", 0.0);                   // focus progress 0..1 (150 ms)
    auto* fl = new QHBoxLayout(m_field);
    fl->setContentsMargins(20, 2, 14, 6);
    fl->setSpacing(10);
    auto* glyph = new QLabel(m_field);
    glyph->setPixmap(th->glyph(Theme::Search, 16, th->muted()).pixmap(16, 16));
    fl->addWidget(glyph);
    m_edit = new QLineEdit(m_field);
    m_edit->setFrame(false);
    m_edit->setPlaceholderText(tr("Search or enter an address"));
    m_edit->setStyleSheet("QLineEdit{background:transparent;border:none;padding:0;}");
    fl->addWidget(m_edit, 1);
    m_google = new PillButton(tr("Google"), m_field);
    m_youtube = new PillButton(tr("YouTube"), m_field);
    for (auto* b : {m_google, m_youtube}) {
        b->setFixedHeight(28);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        fl->addWidget(b);
    }
    connect(m_google, &QPushButton::clicked, this, [this] { m_useYoutube = false; refresh(); m_edit->setFocus(); });
    connect(m_youtube, &QPushButton::clicked, this, [this] { m_useYoutube = true; refresh(); m_edit->setFocus(); });
    connect(m_edit, &QLineEdit::returnPressed, this, &StartPage::submit);
    // 14px antialiased search card: #E5E7EB hairline, #D1D5DB on hover, soft blue ring on focus (150 ms fade), soft shadow.
    RoundedSurface::install(m_field, {[] { return 14.0; },
                                      [] { return Theme::instance()->surface(); },
                                      [this] {
                                          auto* t = Theme::instance();
                                          const QColor rest = m_field->underMouse() ? (t->dark() ? t->muted() : QColor("#D1D5DB")) : t->hairline();
                                          QColor ring = t->accent();
                                          ring.setAlpha(150);
                                          return mix(rest, ring, m_field->property("fp").toReal());
                                      },
                                      true, QMargins(4, 2, 4, 6)});
    auto* focusAnim = new QVariantAnimation(m_field);
    focusAnim->setDuration(150);
    focusAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(focusAnim, &QVariantAnimation::valueChanged, m_field, [this](const QVariant& v) {
        m_field->setProperty("fp", v); m_field->update();
    });
    connect(qApp, &QApplication::focusChanged, m_field, [this, focusAnim](QWidget*, QWidget* now) {
        const qreal target = now == m_edit ? 1.0 : 0.0;
        if (qFuzzyCompare(m_field->property("fp").toReal() + 1, target + 1)) return;
        focusAnim->stop();
        focusAnim->setStartValue(m_field->property("fp").toReal());
        focusAnim->setEndValue(target);
        focusAnim->start();
    });
    col->addWidget(m_field);

    // site shortcuts: click to prefill "@yt " etc.
    m_sites = new QWidget(m_col);
    auto* sl = new QHBoxLayout(m_sites);
    sl->setContentsMargins(0, 0, 0, 0);
    sl->setSpacing(6);
    auto* sll = new QLabel(tr("Site Shortcuts:"), m_sites);
    sll->setObjectName("SitesLabel");
    sl->addStretch(1);
    sl->addWidget(sll);
    struct SC { const char* kw; QString label; const char* url; };
    for (const SC& c : {SC{"@yt", tr("@yt YouTube"), "https://www.youtube.com"}, SC{"@gh", tr("@gh GitHub"), "https://github.com"},
                        SC{"@wiki", tr("@wiki Wikipedia"), "https://en.wikipedia.org"}, SC{"@g", tr("@g Google"), "https://www.google.com"}}) {
        auto* b = new PillButton(c.label, m_sites);    // @yt / @gh / @wiki chips: full 999px pills
        b->setPadding(10);
        b->setFixedHeight(26);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty("site", true);
        b->setIcon(FaviconCache::instance()->icon(QUrl(c.url), 14));
        b->setIconSize({14, 14});
        connect(b, &QPushButton::clicked, this, [this, kw = QString::fromLatin1(c.kw)] {
            QString t = m_edit->text();
            if (t.startsWith('@')) { const int sp = t.indexOf(' '); t = sp > 0 ? t.mid(sp + 1) : QString(); }
            m_edit->setText(kw + " " + t);
            m_edit->setFocus();
            m_edit->end(false);
        });
        sl->addWidget(b);
    }
    sl->addStretch(1);
    col->addWidget(m_sites);
    m_sites->hide();           // the @yt / @gh / @wiki keywords still work in the field; no row of chips

    // quick actions
    m_chips = new QWidget(m_col);
    auto* cl = new QHBoxLayout(m_chips);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(8);
    cl->addStretch(1);
    struct Chip { const char* id; QString text; };
    for (const Chip& c : {Chip{"switcher", tr("Quick Switcher")}, Chip{"split", tr("Split View")},
                          Chip{"import", tr("Import from Firefox")}, Chip{"settings", tr("Settings")}}) {
        auto* b = new PillButton(c.text, m_chips);
        b->setPadding(14);
        b->setFixedHeight(30);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty("chip", true);
        connect(b, &QPushButton::clicked, this, [this, id = QString::fromLatin1(c.id)] { emit action(id); });
        cl->addWidget(b);
    }
    cl->addStretch(1);
    col->addWidget(m_chips);
    m_chips->hide();           // Ctrl+K reaches all of these; the page stays calm

    m_links = new QWidget(m_col);
    m_linkGrid = new QGridLayout(m_links);
    m_linkGrid->setContentsMargins(0, 2, 0, 0);
    m_linkGrid->setHorizontalSpacing(12);
    m_linkGrid->setVerticalSpacing(12);
    col->addWidget(m_links);
    // Bookmarks row (off unless the user turns it on in Settings › Appearance or the bookmarks setting): Ctrl+K and
    // the bookmarks popover reach them either way.
    m_bmRow = new QWidget(m_col);
    m_bmGrid = new QGridLayout(m_bmRow);
    m_bmGrid->setContentsMargins(0, 10, 0, 0);
    m_bmGrid->setHorizontalSpacing(6);
    m_bmGrid->setVerticalSpacing(6);
    col->addWidget(m_bmRow);
    m_bmRow->hide();
    if (dashboard) buildDashboard();

    m_relink.setSingleShot(true);
    m_relink.setInterval(0);
    connect(&m_relink, &QTimer::timeout, this, &StartPage::rebuildLinks);
    connect(Theme::instance(), &Theme::changed, this, &StartPage::refresh);
    connect(Workspace::instance(), &Workspace::pinsChanged, this, [this] { if (isVisible()) rebuildLinks(); });
    refresh();
}

void StartPage::refresh() {
    if (m_dash && isVisible()) fillDashboard();
    auto* th = Theme::instance();
    m_title->setFont(th->uiFont(width() < 520 ? 15 : 17));
    m_wideTitle = width() >= 520;
    m_title->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
    if (m_clock) {
        m_clock->setText(clockText());
    }
    m_field->update();
    m_edit->setFont(th->uiFont(15));
    m_google->setFont(th->uiFont(12, QFont::Medium));
    m_youtube->setFont(th->uiFont(12, QFont::Medium));
    stylePill(m_google, !m_useYoutube);
    stylePill(m_youtube, m_useYoutube);
    if (auto* pb = qobject_cast<PillButton*>(m_wallBtn)) {
        pb->setIcon(th->glyph(Theme::Image, 15, th->muted()));
        pb->setColors(QColor(Qt::transparent), th->fill(), QColor(Qt::transparent), th->text2());
    }
    m_footer->setFont(th->uiFont(11));
    m_footer->setStyleSheet(QString("color:%1;background:transparent;").arg(th->muted().name()));
    for (auto* l : m_sites->findChildren<QLabel*>()) { l->setFont(th->uiFont(11)); l->setStyleSheet(QString("color:%1;").arg(th->muted().name())); }
    for (auto* b : m_sites->findChildren<QPushButton*>()) {
        b->setFont(th->uiFont(11, QFont::Medium));
        stylePill(b, false);
    }
    m_wallKey.clear();      // re-read the wallpaper
    update();
    for (auto* b : m_chips->findChildren<QPushButton*>()) {
        b->setFont(th->uiFont(12, QFont::Medium));
        stylePill(b, false);
    }
    rebuildLinks();
}

void StartPage::focusSearch() { m_edit->setFocus(); m_edit->selectAll(); }

void StartPage::submit() {
    QString t = m_edit->text().trimmed();
    if (t.isEmpty()) return;
    if (m_useYoutube && !Search::looksLikeUrl(t)) t = "yt " + t;
    const auto r = Search::instance()->resolve(t);
    if (r.kind == Search::Resolved::Url && r.url.isValid()) { m_edit->clear(); emit navigate(r.url); }
}

bool StartPage::showsBookmarks() { return Database::setting("ntp.showBookmarks", false).toBool(); }
void StartPage::setShowsBookmarks(bool on) { Database::setSetting("ntp.showBookmarks", on); }

void StartPage::rebuildBookmarks() {
    while (auto* it = m_bmGrid->takeAt(0)) { if (auto* w = it->widget()) { w->hide(); w->deleteLater(); } delete it; }
    auto* ws = Workspace::instance();
    const QString sp = ws->currentSpaceId();
    const auto list = showsBookmarks() ? ws->bookmarks(sp) : QList<Pin>();
    m_bmRow->setVisible(!list.isEmpty());
    if (list.isEmpty()) return;
    // The default Bookmarks folder first (what the star saves), then the rest; 8 at most.
    const QString def = Database::setting("bookmarks.default." + sp).toString();
    QList<Pin> pick;
    for (const auto& p : list) if (p.folderId == def && pick.size() < 8) pick << p;
    for (const auto& p : list) if (p.folderId != def && pick.size() < 8) pick << p;
    auto* th = Theme::instance();
    const int cols = std::clamp(m_linkCols * 2, 2, 4);
    for (int i = 0; i < pick.size(); ++i) {
        auto* b = new QPushButton(m_bmRow);
        b->setObjectName("Flat");
        b->setIcon(FaviconCache::instance()->icon(QUrl(pick[i].url), 16));
        b->setIconSize({16, 16});
        b->setFont(th->uiFont(12));
        const QString name = pick[i].title.isEmpty() ? QUrl(pick[i].url).host() : pick[i].title;
        b->setText(" " + QFontMetrics(b->font()).elidedText(name, Qt::ElideRight, 120));
        b->setToolTip(pick[i].url);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QPushButton::clicked, this, [this, u = pick[i].url] { emit navigate(QUrl(u)); });
        m_bmGrid->addWidget(b, i / cols, i % cols);
    }
}

void StartPage::rebuildLinks() {
    rebuildBookmarks();
    while (auto* it = m_linkGrid->takeAt(0)) { if (auto* w = it->widget()) { w->hide(); w->deleteLater(); } delete it; }
    struct L { QString title, url; };
    QList<L> links;
    for (const auto& f : Workspace::instance()->favorites(Workspace::instance()->currentSpaceId())) {
        links.push_back({f.title, f.url});
        if (links.size() == 8) break;
    }
    for (const L& d : {L{"Google", "https://www.google.com"}, L{"YouTube", "https://www.youtube.com"},
                       L{"Wikipedia", "https://www.wikipedia.org"}, L{"GitHub", "https://github.com"}}) {
        if (links.size() >= 6) break;
        bool dup = false;
        for (const auto& l : links) dup |= QUrl(l.url).host().contains(QUrl(d.url).host().remove("www."));
        if (!dup) links.push_back(d);
    }
    // Tiles: 92 px cards with 12 px gaps, as many columns as fit (up to 8); one row when the page is short.
    const int avail = std::max(120, std::min(720, width() - 48));
    m_linkCols = std::clamp((avail + 4) / (SiteTile::kTile + 12), 1, 8);
    const int rows = height() < 560 ? 1 : 2;
    const int count = std::min<int>(links.size(), m_linkCols * rows);
    for (int i = 0; i < count; ++i) {
        auto* b = new SiteTile(links[i].title, links[i].url, m_links);
        connect(b, &QAbstractButton::clicked, this, [this, u = links[i].url] { emit navigate(QUrl(u)); });
        m_linkGrid->addWidget(b, i / m_linkCols, i % m_linkCols, Qt::AlignHCenter);
    }
    m_linkGrid->setColumnStretch(0, 0);
}

// What fits, by priority: search field, then the title, then one row of sites, the clock, a second row, and the
// dashboard cards last. A section that doesn't fit is hidden whole, never squeezed into the one below it.
void StartPage::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    if (isVisible()) fitToSize();      // hidden New Tabs (one per tab in the stack) fit when they're shown
}

void StartPage::fitToSize() {
    // The search hint is the longest wording that fits beside the Google / YouTube pills, measured once laid out.
    // In a narrow pane the Google / YouTube pills step aside; Enter still searches the engine last chosen.
    QTimer::singleShot(0, this, [this] {
        const QString hints[] = {tr("Search or enter an address"), tr("Search or type a URL"), tr("Search")};
        const QFontMetrics fm = m_edit->fontMetrics();
        const int fieldRoom = m_field->width() - 20 - 14 - 16 - 10 - 6;          // margins, glyph, its gap, edit padding
        const int pills = m_google->sizeHint().width() + m_youtube->sizeHint().width() + 20;
        const bool showPills = fieldRoom - pills >= fm.horizontalAdvance(hints[1]);
        m_google->setVisible(showPills);
        m_youtube->setVisible(showPills);
        const int room = fieldRoom - (showPills ? pills : 0);
        for (const QString& h : hints)
            if (fm.horizontalAdvance(h) <= room || h == hints[2]) {
                if (m_edit->placeholderText() != h) m_edit->setPlaceholderText(h);
                break;
            }
    });
    const bool wide = width() >= 520;
    if (wide != m_wideTitle || !m_fitOnce) {
        m_wideTitle = wide;
        m_fitOnce = true;
        m_title->setFont(Theme::instance()->uiFont(wide ? 17 : 15));
    }
    if (m_clock) {
        m_clock->setVisible(width() >= 640 && height() >= 420);
        m_clock->adjustSize();
        // Under the wallpaper button (top-right corner), right-aligned with it.
        const int right = m_wallBtn ? m_wallBtn->mapTo(this, QPoint(m_wallBtn->width(), 0)).x() : width() - 24;
        const int top = m_wallBtn ? m_wallBtn->mapTo(this, QPoint(0, m_wallBtn->height())).y() + 8 : 22;
        m_clock->move(right - m_clock->width(), top);
        m_clock->raise();
    }
    m_hero->setVisible(height() >= 420);
    m_hero->setCompact(width() < 560 || height() < 560);
    m_title->setVisible(height() >= 360);
    m_links->setVisible(height() >= 300);
    if (m_dash) {
        const bool want = height() >= 720 && width() >= 560
                          && EditionManager::instance()->setting("ntp.layout", "standard").toString() != "minimal";
        if (want != m_dash->isVisibleTo(m_col)) {
            m_dash->setVisible(want);
            if (want) QTimer::singleShot(0, this, [this] { fillDashboard(); });
        }
    }
    const int avail = std::max(120, std::min(720, width() - 48));
    const int cols = std::clamp((avail + 4) / (SiteTile::kTile + 12), 1, 8);
    const int rows = height() < 560 ? 1 : 2;
    // Never rebuild inside a resize: Qt can be in the middle of showing one of these buttons (a layout activation
    // reaches this resize), and deleting it there crashed. Re-grid on the next turn of the event loop instead.
    if (cols != m_linkCols || rows != m_linkRows) { m_linkRows = rows; m_relink.start(); }
}

QString StartPage::wallpaper() { return Database::setting("newtab.wall", QString()).toString(); }
void StartPage::setWallpaper(const QString& key) { Database::setSetting("newtab.wall", key); }

void StartPage::chooseWall() {
    QMenu m(this);
    const QString cur = wallpaper();
    struct W { const char* key; QString name; };
    for (const W& w : {W{"", tr("Plain White")}, W{"dawn", tr("Dawn Glow")}, W{"mist", tr("Mist Blue")},
                       W{"sand", tr("Warm Sand")}, W{"sage", tr("Sage")}}) {
        auto* a = m.addAction(w.name, this, [this, k = QString::fromLatin1(w.key)] { setWallpaper(k); m_wallKey.clear(); update(); });
        a->setCheckable(true);
        a->setChecked(cur == QLatin1String(w.key));
    }
    m.addSeparator();
    m.addAction(tr("Choose Image…"), this, [this] {
        const QString f = QFileDialog::getOpenFileName(window(), tr("Wallpaper for new tabs"), {}, tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
        if (!f.isEmpty()) { setWallpaper("file:" + f); m_wallKey.clear(); update(); }
    });
    m.exec(m_wallBtn->mapToGlobal(QPoint(0, m_wallBtn->height() + 4)));
}

void StartPage::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), 12, 12);
    p.setClipPath(clip);
    auto* th = Theme::instance();
    p.fillRect(rect(), th->surface());
    QString key = wallpaper();
    const bool redesigned = !EditionManager::instance()->is(Edition::Minimal);
    if (redesigned && key.isEmpty() && !th->backgroundImage().isEmpty()) key = "file:" + th->backgroundImage();   // Premium background
    if (key != m_wallKey) {
        m_wallKey = key;
        m_wallPix = key.startsWith("file:") ? QPixmap(key.mid(5)) : QPixmap();
    }
    if (redesigned && key.isEmpty()) {                 // Balanced / Premium: the theme preset's soft backdrop, light and dark
        QLinearGradient g(rect().topLeft(), rect().bottomLeft());
        g.setColorAt(0, th->palette().ntpTop);
        g.setColorAt(1, th->palette().ntpBottom);
        p.fillRect(rect(), g);
        return;
    }
    if (th->dark() && m_wallPix.isNull()) return;
    const QRectF r = rect();
    auto blob = [&](QPointF c, qreal rad, QColor col) {
        QRadialGradient g(c, rad);
        g.setColorAt(0, col);
        col.setAlpha(0);
        g.setColorAt(1, col);
        p.fillRect(r, g);
    };
    const qreal R = std::max(r.width(), r.height());
    if (!m_wallPix.isNull()) {                         // cover-fit, then a soft white veil so the UI stays readable
        const QPixmap s = m_wallPix.scaled(size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        p.drawPixmap((width() - s.width()) / 2, (height() - s.height()) / 2, s);
        p.fillRect(r, QColor(255, 255, 255, 70));
    } else if (key.startsWith("grad:")) {             // Settings › Appearance: two-colour pastel gradient
        const QStringList c = key.mid(5).split(',');
        if (c.size() == 2 && QColor::isValidColorName(c[0]) && QColor::isValidColorName(c[1])) {
            QLinearGradient g(r.topLeft(), r.bottomRight());
            g.setColorAt(0, QColor(c[0]));
            g.setColorAt(1, QColor(c[1]));
            p.fillRect(r, g);
        }
    } else if (key == "dawn") {
        blob({r.width() * 0.15, r.height() * 0.85}, R * 0.6, QColor(253, 222, 206, 200));
        blob({r.width() * 0.85, r.height() * 0.2}, R * 0.55, QColor(226, 214, 246, 200));
        blob({r.width() * 0.6, r.height() * 0.9}, R * 0.45, QColor(214, 236, 240, 170));
    } else if (key == "mist") {
        blob({r.width() * 0.2, r.height() * 0.2}, R * 0.65, QColor(214, 228, 246, 210));
        blob({r.width() * 0.85, r.height() * 0.85}, R * 0.55, QColor(226, 236, 248, 200));
    } else if (key == "sand") {
        blob({r.width() * 0.25, r.height() * 0.8}, R * 0.65, QColor(244, 232, 214, 220));
        blob({r.width() * 0.85, r.height() * 0.15}, R * 0.5, QColor(250, 240, 226, 200));
    } else if (key == "sage") {
        blob({r.width() * 0.2, r.height() * 0.3}, R * 0.6, QColor(218, 236, 224, 220));
        blob({r.width() * 0.8, r.height() * 0.85}, R * 0.55, QColor(230, 242, 234, 200));
    }
}

void StartPage::dragEnterEvent(QDragEnterEvent* e) {
    for (const QUrl& u : e->mimeData()->urls())
        if (u.isLocalFile() && QStringList{"png", "jpg", "jpeg", "webp", "bmp"}.contains(QFileInfo(u.toLocalFile()).suffix().toLower())) {
            e->acceptProposedAction();
            return;
        }
}

void StartPage::dropEvent(QDropEvent* e) {
    for (const QUrl& u : e->mimeData()->urls())
        if (u.isLocalFile()) { setWallpaper("file:" + u.toLocalFile()); m_wallKey.clear(); update(); e->acceptProposedAction(); return; }
}

void StartPage::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    fitToSize();
    m_relink.stop();
    rebuildLinks();
    if (m_dash) fillDashboard();
    if (m_clockTimer) {
        m_clockTimer->start();
        m_clock->setText(clockText());
        m_title->setText(greeting());
    }
}

void StartPage::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    if (m_clockTimer) m_clockTimer->stop();           // nothing ticks behind a page
}

// ================================================================ dashboard (Balanced, Premium)
QString StartPage::clockText() const {
    auto* th = Theme::instance();
    const QDateTime now = QDateTime::currentDateTime();
    return QStringLiteral("<div style='font-size:38px;font-weight:600;color:%1;letter-spacing:-0.5px'>%2</div>"
                          "<div style='font-size:14px;color:%3;margin-top:2px'>%4</div>")
        .arg(th->text().name(), QLocale().toString(now.time(), QLocale::ShortFormat), th->text2().name(),
             QLocale().toString(now.date(), QStringLiteral("ddd, d MMM")));
}

QString StartPage::greeting() const {
    const int h = QTime::currentTime().hour();
    return h < 5 ? tr("Good night") : h < 12 ? tr("Good morning") : h < 18 ? tr("Good afternoon") : tr("Good evening");
}

void StartPage::buildDashboard() {
    m_clockTimer = new QTimer(this);
    m_clockTimer->setInterval(20000);
    connect(m_clockTimer, &QTimer::timeout, this, [this] {
        m_clock->setText(clockText());
        m_title->setText(greeting());
    });
    m_dash = new QWidget(m_col);
    m_dashGrid = new QGridLayout(m_dash);
    m_dashGrid->setContentsMargins(0, 6, 0, 0);
    m_dashGrid->setSpacing(10);
    m_col->layout()->addWidget(m_dash);
    const QString layout = EditionManager::instance()->setting("ntp.layout", "standard").toString();
    if (layout == "minimal") { m_dash->hide(); m_chips->hide(); }
}

QWidget* StartPage::dashCard(const QString& title, int glyph) {
    auto* th = Theme::instance();
    auto* c = ui::card(m_dash, false);
    auto* l = new QVBoxLayout(c);
    l->setContentsMargins(14, 12, 14, 12);
    l->setSpacing(4);
    auto* head = new QHBoxLayout;
    auto* ic = new QLabel(c);
    ic->setPixmap(th->glyph(Theme::Glyph(glyph), 14, th->accent()).pixmap(14, 14));
    head->addWidget(ic);
    auto* t = new QLabel(title, c);
    t->setFont(th->uiFont(12, QFont::DemiBold));
    t->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
    head->addWidget(t, 1);
    l->addLayout(head);
    return c;
}

static QPushButton* dashRow(QWidget* parent, const QString& text, const QString& tip = {}) {
    auto* b = new QPushButton(text, parent);
    b->setObjectName("Ghost");
    b->setCursor(Qt::PointingHandCursor);
    b->setToolTip(tip);
    b->setStyleSheet("text-align:left;padding:4px 6px;");
    QFontMetrics fm(b->font());
    b->setText(fm.elidedText(text, Qt::ElideRight, 250));
    return b;
}

void StartPage::fillDashboard() {
    if (!m_dash || m_dash->isHidden()) return;
    while (auto* it = m_dashGrid->takeAt(0)) { if (auto* w = it->widget()) { w->hide(); w->deleteLater(); } delete it; }
    auto* em = EditionManager::instance();
    auto* th = Theme::instance();
    QList<QWidget*> cards;
    auto on = [em](const char* key) { return em->setting(QString("ntp.widgets.") + key, true).toBool(); };

    if (on("continue")) {
        auto* c = dashCard(tr("Continue browsing"), Theme::Clock);
        auto q = Database::exec("SELECT url,title FROM history WHERE url LIKE 'http%' ORDER BY last_visit DESC LIMIT 4");
        int n = 0;
        while (q.next()) {
            const QUrl u(q.value(0).toString());
            auto* b = dashRow(c, q.value(1).toString().isEmpty() ? u.host() : q.value(1).toString(), u.toString());
            b->setIcon(FaviconCache::instance()->icon(u, 14));
            connect(b, &QPushButton::clicked, this, [this, u] { emit navigate(u); });
            c->layout()->addWidget(b);
            ++n;
        }
        if (!n) c->layout()->addWidget(ui::caption(tr("Pages you visit show up here."), c));
        cards << c;
    }
    if (on("notes")) {
        auto* c = dashCard(tr("Notes"), Theme::Note);
        auto q = Database::exec("SELECT title FROM notes ORDER BY updated DESC LIMIT 3");
        int n = 0;
        while (q.next()) {
            auto* b = dashRow(c, q.value(0).toString().isEmpty() ? tr("Untitled note") : q.value(0).toString());
            connect(b, &QPushButton::clicked, this, [this] { emit action("notes"); });
            c->layout()->addWidget(b);
            ++n;
        }
        auto* add = dashRow(c, n ? tr("All notes") : tr("Write a note"));
        add->setIcon(th->glyph(n ? Theme::ChevronRight : Theme::Add, 12, th->accent()));
        connect(add, &QPushButton::clicked, this, [this] { emit action("notes"); });
        c->layout()->addWidget(add);
        cards << c;
    }
    if (em->allows(Feature::WidgetNewTab) && on("tasks")) {          // Premium: today's tasks
        auto* c = dashCard(tr("Today"), Theme::CheckSquare);
        const QString day = QDate::currentDate().toString(Qt::ISODate);
        auto q = Database::exec("SELECT id,text,done FROM tasks WHERE day=? ORDER BY position, rowid", {day});
        while (q.next()) {
            auto* cb = new QCheckBox(q.value(1).toString(), c);
            cb->setChecked(q.value(2).toBool());
            const QString id = q.value(0).toString();
            connect(cb, &QCheckBox::toggled, this, [id](bool done) { Database::exec("UPDATE tasks SET done=? WHERE id=?", {done ? 1 : 0, id}); });
            c->layout()->addWidget(cb);
        }
        auto* add = new QLineEdit(c);
        add->setPlaceholderText(tr("Add a task and press Enter"));
        connect(add, &QLineEdit::returnPressed, this, [this, add, day] {
            const QString t = add->text().trimmed();
            if (t.isEmpty()) return;
            Database::exec("INSERT INTO tasks(id,text,done,day,position) VALUES(?,?,0,?,(SELECT COUNT(*) FROM tasks WHERE day=?))",
                           {Database::newId(), t, day, day});
            QTimer::singleShot(0, this, &StartPage::fillDashboard);
        });
        c->layout()->addWidget(add);
        cards << c;
    }
    if (em->allows(Feature::WidgetNewTab) && on("focus")) {          // Premium: focus timer (shared by every New Tab)
        static QDateTime focusEnd;
        auto* c = dashCard(tr("Focus"), Theme::Timer);
        auto* time = new QLabel(c);
        time->setFont(th->headerFont(26, QFont::Bold));
        auto* row = new QHBoxLayout;
        auto* start = ui::secondary(QString(), c);
        auto* t = new QTimer(c);
        auto paint = [time, start] {
            const qint64 left = focusEnd.isValid() ? QDateTime::currentDateTime().secsTo(focusEnd) : 25 * 60;
            if (focusEnd.isValid() && left <= 0) { focusEnd = QDateTime(); time->setText(QObject::tr("Done")); start->setText(QObject::tr("Start 25 min")); return; }
            time->setText(QStringLiteral("%1:%2").arg(left / 60, 2, 10, QChar('0')).arg(left % 60, 2, 10, QChar('0')));
            start->setText(focusEnd.isValid() ? QObject::tr("Stop") : QObject::tr("Start 25 min"));
        };
        connect(t, &QTimer::timeout, c, paint);
        connect(start, &QPushButton::clicked, c, [paint, t] {
            focusEnd = focusEnd.isValid() ? QDateTime() : QDateTime::currentDateTime().addSecs(25 * 60);
            if (focusEnd.isValid()) t->start(1000); else t->stop();
            paint();
        });
        if (focusEnd.isValid()) t->start(1000);
        paint();
        c->layout()->addWidget(time);
        row->addWidget(start);
        row->addStretch(1);
        static_cast<QVBoxLayout*>(c->layout())->addLayout(row);
        cards << c;
    }
    for (int i = 0; i < cards.size(); ++i) m_dashGrid->addWidget(cards[i], i / 2, i % 2);
    for (int c = 0; c < 2; ++c) m_dashGrid->setColumnStretch(c, 1);
}

} // namespace sb
