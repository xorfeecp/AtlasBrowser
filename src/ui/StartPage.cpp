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
    setStyleSheet(QString("#StartPage{background:%1;border-radius:12px;}").arg(th->surface().name()));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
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
    m_edit->setPlaceholderText(tr("Ask anything or paste link…"));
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
    setStyleSheet(QString("#StartPage{background:%1;border-radius:12px;}").arg(th->surface().name()));
    m_title->setFont(th->headerFont(width() < 520 ? 24 : 32, QFont::Bold));
    m_title->setStyleSheet(QString("color:%1;").arg(th->text().name()));
    m_field->setStyleSheet(QString("#StartField{background:%1;border:1px solid %2;border-radius:14px;}")
                               .arg(th->surface().name(), th->hairline().name(QColor::HexArgb)));
    m_edit->setFont(th->uiFont(15));
    m_google->setFont(th->uiFont(12, QFont::Medium));
    m_youtube->setFont(th->uiFont(12, QFont::Medium));
    m_google->setStyleSheet(pillCss(th, !m_useYoutube));
    m_youtube->setStyleSheet(pillCss(th, m_useYoutube));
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

void StartPage::showEvent(QShowEvent* e) {
    QWidget::showEvent(e);
    rebuildLinks();
}

} // namespace sb
