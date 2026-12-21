#include "ui/MediaPill.h"
#include "ui/BrowserTab.h"
#include "ui/Theme.h"
#include "storage/Database.h"
#include <algorithm>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QVBoxLayout>

namespace sb {

static constexpr int kPillH = 28;      // == the header's 28px buttons; the 36px header keeps 4px above and below

static QToolButton* pillButton(QWidget* parent, int size = 26) {
    auto* b = new QToolButton(parent);
    b->setObjectName("Chrome");
    b->setFixedSize(size, size);
    b->setIconSize({14, 14});
    b->setFocusPolicy(Qt::NoFocus);
    b->setAutoRaise(true);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}

BrowserTab* MediaPill::tab() const { return m_tab; }
bool MediaPill::isDismissedFor(BrowserTab* t) const { return t && m_dismissed == t; }
void MediaPill::clearDismissal(BrowserTab* t) { if (m_dismissed == t) m_dismissed = nullptr; }

bool MediaPill::enabledByUser() { return Database::setting("ui.enableMiniMediaPlayer", true).toBool(); }

MediaPill::MediaPill(QWidget* parent) : QFrame(parent) {
    setObjectName("MediaPillHost");          // painted here (the old #MediaPill qss box was taller than the header)
    setAttribute(Qt::WA_Hover);
    setCursor(Qt::PointingHandCursor);
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(8, 6, 6, 6);
    lay->setSpacing(8);
    m_art = new QLabel(this);
    m_art->setFixedSize(30, 30);
    m_art->setAlignment(Qt::AlignCenter);
    lay->addWidget(m_art);
    auto* text = new QVBoxLayout;
    text->setSpacing(0);
    m_title = new QLabel(tr("What's Playing"), this);
    m_title->setFont(Theme::instance()->headerFont(12, QFont::DemiBold));
    m_title->setMinimumWidth(10);
    m_artist = new QLabel(this);
    m_artist->setFont(Theme::instance()->uiFont(11));
    m_artist->setMinimumWidth(10);
    text->addWidget(m_title);
    text->addWidget(m_artist);
    lay->addLayout(text, 1);
    m_play = pillButton(this);
    m_next = pillButton(this);
    m_mute = pillButton(this);
    lay->addWidget(m_play);
    lay->addWidget(m_next);
    lay->addWidget(m_mute);
    // x: not in the layout. Card: floats in the top-right corner; pill: sits at the right end (space is reserved).
    m_close = pillButton(this, 18);
    m_close->setIconSize({10, 10});
    m_close->setAccessibleName(tr("Stop and close the player"));
    m_close->hide();

    connect(m_play, &QToolButton::clicked, this, [this] {
        if (m_tab && m_tab->view()) m_tab->view()->executeScript("window.__sbMedia && window.__sbMedia.toggle()");
        m_playing = !m_playing;
        refreshButtons();
    });
    connect(m_next, &QToolButton::clicked, this, [this] {
        if (m_tab && m_tab->view()) m_tab->view()->executeScript("window.__sbMedia && window.__sbMedia.next()");
    });
    connect(m_mute, &QToolButton::clicked, this, [this] {
        if (m_tab && m_tab->view()) m_tab->view()->setMuted(!m_tab->view()->isMuted());
        QMetaObject::invokeMethod(this, &MediaPill::refreshButtons, Qt::QueuedConnection);
    });
    connect(m_close, &QToolButton::clicked, this, [this] {
        BrowserTab* t = m_tab;
        if (t && t->view()) {
            // Pause every <audio>/<video> of the page; mute as a fallback for audio the page doesn't expose (Web Audio).
            t->view()->executeScript("document.querySelectorAll('audio,video').forEach(function(m){try{m.pause()}catch(e){}});"
                                     "true");
            if (t->isPlayingAudio()) t->view()->setMuted(true);
        }
        m_dismissed = t;
        setTab(nullptr);
        emit dismissed(t);
    });
    connect(Theme::instance(), &Theme::changed, this, [this] { refreshButtons(); update(); });
    setPillMode(false);
    hide();
}

void MediaPill::setPillMode(bool pill) {
    m_pill = pill;
    auto* lay = static_cast<QHBoxLayout*>(layout());
    m_artist->setVisible(!pill);
    m_next->setVisible(!pill);
    m_mute->setVisible(!pill);
    m_title->setVisible(true);
    if (pill) {
        setFixedHeight(kPillH);
        setMinimumWidth(0);
        setMaximumWidth(240);
        lay->setContentsMargins(6, 0, 4 + 18 + 2, 0);     // right: room for the x
        lay->setSpacing(6);
        m_art->setFixedSize(16, 16);
        m_play->setFixedSize(22, 22);
        m_title->setFont(Theme::instance()->uiFont(12, QFont::Medium));
    } else {
        setMinimumHeight(0);
        setMaximumHeight(QWIDGETSIZE_MAX);
        setFixedHeight(44);
        setMaximumWidth(QWIDGETSIZE_MAX);
        lay->setContentsMargins(8, 6, 6, 6);
        lay->setSpacing(8);
        m_art->setFixedSize(30, 30);
        m_play->setFixedSize(26, 26);
        m_title->setFont(Theme::instance()->headerFont(12, QFont::DemiBold));
    }
    if (m_tab) setTab(m_tab);             // re-render the art at the new size
    refreshText();
    placeClose();
    updateGeometry();
    update();
}

void MediaPill::setTab(BrowserTab* tab) {
    if (tab && tab != m_tab) { m_fullTitle.clear(); m_fullArtist.clear(); }
    m_tab = tab;
    if (tab) {
        const int px = m_pill ? 16 : 30;
        const QIcon ic = tab->icon();
        m_art->setPixmap((ic.isNull() ? Theme::instance()->glyph(Theme::Volume, px) : ic).pixmap(px, px));
        if (m_fullArtist.isEmpty()) m_fullArtist = tab->url().host();
        if (m_fullTitle.isEmpty()) m_fullTitle = tab->title();
        m_playing = true;
        refreshText();
        refreshButtons();
    }
    syncVisibility();
}

void MediaPill::syncVisibility() {
    const bool show = m_tab && enabledByUser() && m_dismissed != m_tab;
    if (isVisible() != show) setVisible(show);
}

void MediaPill::updateState(const QString& title, const QString& artist, bool playing, bool canNext) {
    if (!title.isEmpty()) m_fullTitle = title;
    if (!artist.isEmpty()) m_fullArtist = artist;
    m_playing = playing;
    m_next->setToolTip(canNext ? tr("Next track") : tr("Skip ahead 10 s"));
    refreshText();
    refreshButtons();
}

// Title / channel are elided against the width they really get (QFontMetrics::elidedText, Qt::ElideRight), so text
// never stops mid-letter in front of the controls.
void MediaPill::refreshText() {
    const QString t = m_fullTitle.isEmpty() ? tr("What's Playing") : m_fullTitle;
    int w = m_title->width();
    if (m_pill) w = std::min(w > 20 ? w : 150, 150);
    if (w < 20) w = 120;
    m_title->setText(QFontMetrics(m_title->font()).elidedText(t, Qt::ElideRight, w));
    m_title->setToolTip(t);
    m_artist->setText(QFontMetrics(m_artist->font()).elidedText(m_fullArtist, Qt::ElideRight, std::max(20, m_artist->width())));
    if (m_pill) {
        // The pill's title is as wide as its text (capped at 150px), never wider.
        const int need = QFontMetrics(m_title->font()).horizontalAdvance(t) + 2;
        m_title->setFixedWidth(std::clamp(need, 24, 150));
    } else {
        m_title->setMinimumWidth(10);
        m_title->setMaximumWidth(QWIDGETSIZE_MAX);
    }
}

void MediaPill::refreshButtons() {
    auto* th = Theme::instance();
    m_play->setIcon(th->glyph(m_playing ? Theme::Pause : Theme::Play, m_pill ? 12 : 14));
    m_next->setIcon(th->glyph(Theme::Next, 14));
    const bool muted = m_tab && m_tab->view() && m_tab->view()->isMuted();
    m_mute->setIcon(th->glyph(muted ? Theme::Mute : Theme::Volume, 14));
    m_close->setIcon(th->glyph(Theme::Close, 10, th->muted()));
}

void MediaPill::placeClose() {
    if (m_pill) m_close->move(width() - 4 - 18, (height() - 18) / 2);
    else m_close->move(width() - 18 - 2, 2);
    m_close->raise();
    m_close->setVisible(m_hover && m_tab);
}

void MediaPill::enterEvent(QEnterEvent* e) { m_hover = true; placeClose(); update(); QFrame::enterEvent(e); }
void MediaPill::leaveEvent(QEvent* e) { m_hover = false; placeClose(); update(); QFrame::leaveEvent(e); }

void MediaPill::resizeEvent(QResizeEvent* e) {
    QFrame::resizeEvent(e);
    refreshText();
    placeClose();
}

void MediaPill::paintEvent(QPaintEvent*) {
    auto* th = Theme::instance();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath path;
    const qreal radius = m_pill ? r.height() / 2 : 10;
    path.addRoundedRect(r, radius, radius);
    p.fillPath(path, m_hover && m_pill ? th->hover() : th->surface());
    p.setPen(QPen(th->dark() ? th->hairline() : QColor("#E5E7EB"), 1));
    p.drawPath(path);
}

void MediaPill::mousePressEvent(QMouseEvent* e) {
    QFrame::mousePressEvent(e);
    if (e->button() == Qt::LeftButton && m_tab) emit jumpToTab(m_tab);
}

} // namespace sb
