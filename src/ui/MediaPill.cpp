#include "ui/MediaPill.h"
#include "ui/BrowserTab.h"
#include "ui/Theme.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QToolButton>
#include <QVBoxLayout>

namespace sb {

static QToolButton* pillButton(QWidget* parent) {
    auto* b = new QToolButton(parent);
    b->setObjectName("Chrome");
    b->setFixedSize(26, 26);
    b->setIconSize({14, 14});
    return b;
}

MediaPill::MediaPill(QWidget* parent) : QFrame(parent) {
    setObjectName("MediaPill");
    setCursor(Qt::PointingHandCursor);
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(8, 6, 6, 6);
    lay->setSpacing(8);
    m_art = new QLabel(this);
    m_art->setFixedSize(30, 30);
    lay->addWidget(m_art);
    auto* text = new QVBoxLayout;
    text->setSpacing(0);
    m_title = new QLabel(tr("What's Playing"), this);
    m_title->setFont(Theme::instance()->headerFont(12, QFont::DemiBold));
    m_artist = new QLabel(this);
    m_artist->setFont(Theme::instance()->uiFont(11));
    text->addWidget(m_title);
    text->addWidget(m_artist);
    lay->addLayout(text, 1);
    m_play = pillButton(this);
    m_next = pillButton(this);
    m_mute = pillButton(this);
    lay->addWidget(m_play);
    lay->addWidget(m_next);
    lay->addWidget(m_mute);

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
    connect(Theme::instance(), &Theme::changed, this, &MediaPill::refreshButtons);
    hide();
}

void MediaPill::setTab(BrowserTab* tab) {
    m_tab = tab;
    setVisible(tab != nullptr);
    if (!tab) return;
    const QIcon ic = tab->icon();
    m_art->setPixmap((ic.isNull() ? Theme::instance()->glyph(Theme::Volume, 30) : ic).pixmap(30, 30));
    if (m_artist->text().isEmpty()) m_artist->setText(tab->url().host());
    m_playing = true;
    refreshButtons();
}

void MediaPill::updateState(const QString& title, const QString& artist, bool playing, bool canNext) {
    QFontMetrics fm(m_title->font());
    m_title->setText(fm.elidedText(title.isEmpty() ? tr("What's Playing") : title, Qt::ElideRight, 120));
    m_artist->setText(QFontMetrics(m_artist->font()).elidedText(artist, Qt::ElideRight, 120));
    m_playing = playing;
    m_next->setToolTip(canNext ? tr("Next track") : tr("Skip ahead 10 s"));
    refreshButtons();
}

void MediaPill::refreshButtons() {
    auto* th = Theme::instance();
    m_play->setIcon(th->glyph(m_playing ? Theme::Pause : Theme::Play, 14));
    m_next->setIcon(th->glyph(Theme::Next, 14));
    const bool muted = m_tab && m_tab->view() && m_tab->view()->isMuted();
    m_mute->setIcon(th->glyph(muted ? Theme::Mute : Theme::Volume, 14));
}

void MediaPill::setCompact(bool compact) {
    m_title->setVisible(!compact);
    m_artist->setVisible(!compact);
    m_next->setVisible(!compact);
    m_mute->setVisible(!compact);
}

void MediaPill::mousePressEvent(QMouseEvent* e) {
    QFrame::mousePressEvent(e);
    if (m_tab) emit jumpToTab(m_tab);
}

} // namespace sb
