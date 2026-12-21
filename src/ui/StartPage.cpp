#include "ui/StartPage.h"
#include "features/FaviconCache.h"
#include "features/Search.h"
#include "model/Workspace.h"
#include "ui/Theme.h"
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
#include <algorithm>

namespace sb {

static QString pillCss(const Theme* th, bool selected) {
    return QString("QPushButton{background:%1;color:%2;border:1px solid %3;border-radius:14px;padding:0 12px;}"
                   "QPushButton:hover{background:%4;}")
        .arg(selected ? th->fill().name() : th->surface().name(), th->text2().name(),
             th->hairline().name(QColor::HexArgb), th->fill().name());
}

StartPage::StartPage(QWidget* parent) : QWidget(parent) {
    setObjectName("StartPage");
    setAttribute(Qt::WA_StyledBackground);
    setFocusPolicy(Qt::NoFocus);
    auto* th = Theme::instance();
    setAcceptDrops(true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 14, 24, 14);
    // "Custom Wallpaper" pill, top centre
    auto* top = new QHBoxLayout;
    top->addStretch(1);
    m_wallBtn = new QPushButton(tr("Custom Wallpaper"), this);
    m_wallBtn->setFixedHeight(26);
    m_wallBtn->setCursor(Qt::PointingHandCursor);
    m_wallBtn->setFocusPolicy(Qt::NoFocus);
    connect(m_wallBtn, &QPushButton::clicked, this, &StartPage::chooseWall);
    top->addWidget(m_wallBtn);
    top->addStretch(1);
    outer->addLayout(top);
    outer->addStretch(5);
    m_col = new QWidget(this);
    m_col->setMaximumWidth(640);
    auto* col = new QVBoxLayout(m_col);
    col->setContentsMargins(0, 0, 0, 0);
    col->setSpacing(18);
    auto* row = new QHBoxLayout;
    row->addStretch(1);
    row->addWidget(m_col, 100);
    row->addStretch(1);
    outer->addLayout(row);
    outer->addStretch(6);
    m_footer = new QLabel(tr("Press Ctrl+K to search  •  Drag any image here to set wallpaper  •  Search Browser"), this);
    m_footer->setAlignment(Qt::AlignCenter);
    outer->addWidget(m_footer);

    m_title = new QLabel(tr("Search the Web"), m_col);
    m_title->setAlignment(Qt::AlignCenter);
    col->addWidget(m_title);

    // search field
    m_field = new QFrame(m_col);
    m_field->setObjectName("StartField");
    m_field->setFixedHeight(52);
    auto* fl = new QHBoxLayout(m_field);
    fl->setContentsMargins(16, 0, 10, 0);
    fl->setSpacing(10);
    auto* glyph = new QLabel(m_field);
    glyph->setPixmap(th->glyph(Theme::Search, 16, th->muted()).pixmap(16, 16));
    fl->addWidget(glyph);
    m_edit = new QLineEdit(m_field);
    m_edit->setFrame(false);
    m_edit->setPlaceholderText(tr("Ask anything, search, or paste link…  (@yt, @gh, @wiki)"));
    m_edit->setStyleSheet("QLineEdit{background:transparent;border:none;padding:0;}");
    fl->addWidget(m_edit, 1);
    m_google = new QPushButton(tr("Google"), m_field);
    m_youtube = new QPushButton(tr("YouTube"), m_field);
    for (auto* b : {m_google, m_youtube}) {
        b->setFixedHeight(28);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        fl->addWidget(b);
    }
    connect(m_google, &QPushButton::clicked, this, [this] { m_useYoutube = false; refresh(); m_edit->setFocus(); });
    connect(m_youtube, &QPushButton::clicked, this, [this] { m_useYoutube = true; refresh(); m_edit->setFocus(); });
    connect(m_edit, &QLineEdit::returnPressed, this, &StartPage::submit);
    auto* sh = new QGraphicsDropShadowEffect(m_field);
    sh->setBlurRadius(18); sh->setOffset(0, 3); sh->setColor(QColor(15, 23, 42, 18));
    m_field->setGraphicsEffect(sh);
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
        auto* b = new QPushButton(c.label, m_sites);
        b->setFixedHeight(24);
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

    // quick actions
    m_chips = new QWidget(m_col);
    auto* cl = new QHBoxLayout(m_chips);
    cl->setContentsMargins(0, 0, 0, 0);
    cl->setSpacing(8);
    cl->addStretch(1);
    struct Chip { const char* id; QString text; };
    for (const Chip& c : {Chip{"switcher", tr("Quick Switcher")}, Chip{"split", tr("Split View")},
                          Chip{"import", tr("Import from Firefox")}, Chip{"settings", tr("Settings")}}) {
        auto* b = new QPushButton(c.text, m_chips);
        b->setFixedHeight(28);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setProperty("chip", true);
        connect(b, &QPushButton::clicked, this, [this, id = QString::fromLatin1(c.id)] { emit action(id); });
        cl->addWidget(b);
    }
    cl->addStretch(1);
    col->addWidget(m_chips);

    m_links = new QWidget(m_col);
    m_linkGrid = new QGridLayout(m_links);
    m_linkGrid->setContentsMargins(0, 4, 0, 0);
    m_linkGrid->setSpacing(8);
    col->addWidget(m_links);

    connect(Theme::instance(), &Theme::changed, this, &StartPage::refresh);
    connect(Workspace::instance(), &Workspace::pinsChanged, this, [this] { if (isVisible()) rebuildLinks(); });
    refresh();
}

void StartPage::refresh() {
    auto* th = Theme::instance();
    m_title->setFont(th->headerFont(width() < 520 ? 24 : 32, QFont::Bold));
    m_title->setStyleSheet(QString("color:%1;").arg(th->text().name()));
    m_field->setStyleSheet(QString("#StartField{background:%1;border:1px solid %2;border-radius:14px;}")
                               .arg(th->surface().name(), th->hairline().name(QColor::HexArgb)));
    m_edit->setFont(th->uiFont(15));
    m_google->setFont(th->uiFont(12, QFont::Medium));
    m_youtube->setFont(th->uiFont(12, QFont::Medium));
    m_google->setStyleSheet(pillCss(th, !m_useYoutube));
    m_youtube->setStyleSheet(pillCss(th, m_useYoutube));
    m_wallBtn->setFont(th->uiFont(11, QFont::Medium));
    m_wallBtn->setStyleSheet(pillCss(th, false));
    m_footer->setFont(th->uiFont(11));
    m_footer->setStyleSheet(QString("color:%1;background:transparent;").arg(th->muted().name()));
    for (auto* l : m_sites->findChildren<QLabel*>()) { l->setFont(th->uiFont(11)); l->setStyleSheet(QString("color:%1;").arg(th->muted().name())); }
    for (auto* b : m_sites->findChildren<QPushButton*>()) {
        b->setFont(th->uiFont(11, QFont::Medium));
        b->setStyleSheet(QString("QPushButton{background:%1;color:%2;border:1px solid %3;border-radius:12px;padding:0 9px;}"
                                 "QPushButton:hover{background:%4;}")
                             .arg(th->surface().name(), th->text2().name(), th->hairline().name(QColor::HexArgb), th->fill().name()));
    }
    m_wallKey.clear();      // re-read the wallpaper
    update();
    for (auto* b : m_chips->findChildren<QPushButton*>()) {
        b->setFont(th->uiFont(12, QFont::Medium));
        b->setStyleSheet(pillCss(th, false));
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

void StartPage::rebuildLinks() {
    while (auto* it = m_linkGrid->takeAt(0)) { delete it->widget(); delete it; }
    struct L { QString title, url; };
    QList<L> links;
    for (const auto& f : Workspace::instance()->favorites(Workspace::instance()->currentSpaceId())) {
        links.push_back({f.title, f.url});
        if (links.size() == 4) break;
    }
    for (const L& d : {L{"Google", "https://www.google.com"}, L{"YouTube", "https://www.youtube.com"},
                       L{"Wikipedia", "https://www.wikipedia.org"}, L{"GitHub", "https://github.com"}}) {
        if (links.size() >= 4) break;
        bool dup = false;
        for (const auto& l : links) dup |= QUrl(l.url).host().contains(QUrl(d.url).host().remove("www."));
        if (!dup) links.push_back(d);
    }
    // Column count from the available width: tiles are >= 150px wide with 8px gaps.
    const int avail = std::max(120, std::min(640, width() - 48));
    m_linkCols = std::clamp((avail + 8) / (150 + 8), 1, 4);
    auto* th = Theme::instance();
    for (int i = 0; i < links.size(); ++i) {
        auto* b = new QPushButton(m_links);
        b->setFixedHeight(38);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);
        b->setIcon(FaviconCache::instance()->icon(QUrl(links[i].url), 16));
        b->setIconSize({16, 16});
        b->setFont(th->uiFont(13, QFont::Medium));
        b->setText("  " + QFontMetrics(b->font()).elidedText(links[i].title, Qt::ElideRight, 96));
        b->setStyleSheet(QString("QPushButton{background:%1;color:%2;border:1px solid %3;border-radius:10px;text-align:left;padding:0 12px;}"
                                 "QPushButton:hover{background:%4;}")
                             .arg(th->surface().name(), th->text().name(), th->hairline().name(QColor::HexArgb), th->fill().name()));
        connect(b, &QPushButton::clicked, this, [this, u = links[i].url] { emit navigate(QUrl(u)); });
        m_linkGrid->addWidget(b, i / m_linkCols, i % m_linkCols);
    }
    for (int c = 0; c < m_linkCols; ++c) m_linkGrid->setColumnStretch(c, 1);
}

void StartPage::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    m_title->setFont(Theme::instance()->headerFont(width() < 520 ? 24 : 32, QFont::Bold));
    const int avail = std::max(120, std::min(640, width() - 48));
    if (std::clamp((avail + 8) / (150 + 8), 1, 4) != m_linkCols) rebuildLinks();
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
    const QString key = wallpaper();
    if (key != m_wallKey) {
        m_wallKey = key;
        m_wallPix = key.startsWith("file:") ? QPixmap(key.mid(5)) : QPixmap();
    }
    if (th->dark()) return;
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
    rebuildLinks();
}

} // namespace sb
