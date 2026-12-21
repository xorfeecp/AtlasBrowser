#include "ui/redesign/MediaController.h"
#include "core/ComUtil.h"
#include "core/WebView.h"
#include "features/FaviconCache.h"
#include "storage/Database.h"
#include "ui/BrowserTab.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSlider>
#include <QTimer>
#include <QVBoxLayout>

namespace sb {

// ===================================================================== artwork cache (page-provided images)
static QHash<QString, QPixmap>& artCache() { static QHash<QString, QPixmap> c; return c; }

static QPixmap rounded(const QPixmap& src, int px, qreal dpr) {
    QPixmap out(int(px * dpr), int(px * dpr));
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, px, px), 8, 8);
    p.setClipPath(clip);
    const QPixmap s = src.scaled(QSize(px, px) * dpr, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    p.drawPixmap(QRectF(0, 0, px, px), s, QRectF((s.width() - px * dpr) / 2, (s.height() - px * dpr) / 2, px * dpr, px * dpr));
    return out;
}

static QString clock(double s) {
    if (s < 0) return {};
    const int t = int(s);
    return t >= 3600 ? QStringLiteral("%1:%2:%3").arg(t / 3600).arg((t / 60) % 60, 2, 10, QChar('0')).arg(t % 60, 2, 10, QChar('0'))
                     : QStringLiteral("%1:%2").arg(t / 60).arg(t % 60, 2, 10, QChar('0'));
}

// ===================================================================== popover
class MediaPopover : public FloatCard {
public:
    MediaPopover(QWidget* window, MediaController* ctl) : FloatCard(window, 320, true), m_ctl(ctl) {
        auto* th = Theme::instance();
        setCardMargins(14, 14, 14, 12);
        body()->setSpacing(10);
        // header: artwork | title / site | go to tab
        auto* head = new QHBoxLayout;
        head->setSpacing(10);
        m_art = new QLabel(this);
        m_art->setFixedSize(44, 44);
        head->addWidget(m_art);
        auto* text = new QVBoxLayout;
        text->setSpacing(1);
        m_title = new QLabel(this);
        m_title->setFont(th->uiFont(13, QFont::DemiBold));
        m_sub = new QLabel(this);
        m_sub->setFont(th->uiFont(12));
        text->addWidget(m_title);
        text->addWidget(m_sub);
        head->addLayout(text, 1);
        m_go = iconButton(Theme::ExternalLink, tr("Go to the tab"));
        head->addWidget(m_go, 0, Qt::AlignTop);
        body()->addLayout(head);
        // progress
        auto* prog = new QHBoxLayout;
        prog->setSpacing(8);
        m_pos = new QLabel(this);
        m_dur = new QLabel(this);
        for (auto* l : {m_pos, m_dur}) { l->setFont(th->uiFont(11)); l->setMinimumWidth(34); }
        m_dur->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_seek = new QSlider(Qt::Horizontal, this);
        m_seek->setRange(0, 1000);
        prog->addWidget(m_pos);
        prog->addWidget(m_seek, 1);
        prog->addWidget(m_dur);
        m_progressRow = new QWidget(this);
        m_progressRow->setLayout(prog);
        prog->setContentsMargins(0, 0, 0, 0);
        body()->addWidget(m_progressRow);
        // controls: prev play next ........ mute volume
        auto* row = new QHBoxLayout;
        row->setSpacing(4);
        m_prev = iconButton(Theme::Back, tr("Previous"));
        m_play = iconButton(Theme::Play, tr("Play"));
        m_play->setFixedSize(34, 34);
        m_play->setIconSize({18, 18});
        m_next = iconButton(Theme::Forward, tr("Next"));
        row->addWidget(m_prev);
        row->addWidget(m_play);
        row->addWidget(m_next);
        row->addStretch(1);
        m_mute = iconButton(Theme::Volume, tr("Mute"));
        m_vol = new QSlider(Qt::Horizontal, this);
        m_vol->setRange(0, 100);
        m_vol->setFixedWidth(88);
        row->addWidget(m_mute);
        row->addWidget(m_vol);
        body()->addLayout(row);
        // other sessions
        m_others = new QWidget(this);
        m_othersLay = new QVBoxLayout(m_others);
        m_othersLay->setContentsMargins(0, 4, 0, 0);
        m_othersLay->setSpacing(2);
        body()->addWidget(m_others);

        connect(m_play, &QToolButton::clicked, this, [this] { m_ctl->togglePlay(m_tab); });
        connect(m_next, &QToolButton::clicked, this, [this] { m_ctl->next(m_tab); });
        connect(m_prev, &QToolButton::clicked, this, [this] { m_ctl->previous(m_tab); });
        connect(m_go, &QToolButton::clicked, this, [this] { if (m_tab) emit m_ctl->jumpToTab(m_tab); hide(); });
        connect(m_mute, &QToolButton::clicked, this, [this] {
            if (const auto* s = m_ctl->session(m_tab)) m_ctl->setMuted(!s->muted, m_tab);
        });
        connect(m_seek, &QSlider::sliderReleased, this, [this] {
            if (const auto* s = m_ctl->session(m_tab); s && s->duration > 0) m_ctl->seek(s->duration * m_seek->value() / 1000.0, m_tab);
        });
        connect(m_vol, &QSlider::sliderReleased, this, [this] { m_ctl->setVolume(m_vol->value() / 100.0, m_tab); });
        connect(m_vol, &QSlider::valueChanged, this, [this](int v) { if (m_vol->isSliderDown()) m_ctl->setVolume(v / 100.0, m_tab); });
        m_tick = new QTimer(this);                       // live position only while the popover is open
        m_tick->setInterval(1000);
        connect(m_tick, &QTimer::timeout, this, [this] { m_ctl->refreshAll(); });
        connect(ctl_(), &MediaController::changed, this, [this] { refresh(); });
    }
    void openFor(QWidget* anchor, const QRect& bounds) {
        refresh();
        adjustSize();
        const QRect a(anchor->mapToGlobal(QPoint(0, 0)), anchor->size());
        const int pad = 14;                              // FloatCard shadow margin
        QPoint card(a.right() - (width() - 2 * pad) + 1, a.bottom() + 6);
        if (bounds.isValid()) {                          // stay inside the browser window
            card.setX(std::clamp(card.x(), bounds.left() + 6, std::max(bounds.left() + 6, bounds.right() - (width() - 2 * pad) - 6)));
            card.setY(std::min(card.y(), std::max(bounds.top() + 6, bounds.bottom() - (height() - 2 * pad) - 6)));
        }
        showAt(card);
        m_tick->start();
    }
    void refresh() {
        auto* th = Theme::instance();
        m_tab = m_ctl->current();
        const auto* s = m_ctl->session(m_tab);
        if (!s) { hide(); return; }
        const QFontMetrics fm(m_title->font());
        m_title->setText(fm.elidedText(s->title.isEmpty() ? tr("Untitled media") : s->title, Qt::ElideRight, 196));
        m_title->setToolTip(s->title);
        const QString sub = s->artist.isEmpty() ? s->site : s->artist + QStringLiteral(" · ") + s->site;
        m_sub->setText(QFontMetrics(m_sub->font()).elidedText(sub, Qt::ElideRight, 196));
        m_sub->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        for (auto* l : {m_pos, m_dur}) l->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        // artwork, else the site's icon on a soft tile
        const qreal dpr = devicePixelRatioF();
        QPixmap art = artCache().value(s->artwork);
        if (art.isNull()) {
            QPixmap tile(int(44 * dpr), int(44 * dpr));
            tile.setDevicePixelRatio(dpr);
            tile.fill(Qt::transparent);
            QPainter p(&tile);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(th->palette().fill);
            p.drawRoundedRect(QRectF(0, 0, 44, 44), 8, 8);
            const QIcon ic = s->tab ? s->tab->icon() : QIcon();
            (ic.isNull() ? th->glyph(Theme::Volume, 20, th->text2()) : ic).paint(&p, QRect(12, 12, 20, 20));
            m_art->setPixmap(tile);
        } else {
            m_art->setPixmap(rounded(art, 44, dpr));
        }
        m_play->setIcon(th->glyph(s->playing ? Theme::Pause : Theme::Play, 18, th->accent()));
        m_play->setToolTip(s->playing ? tr("Pause") : tr("Play"));
        m_prev->setToolTip(s->canPrev ? tr("Previous track") : tr("Back 10 seconds"));
        m_next->setToolTip(s->canNext ? tr("Next track") : tr("Forward 10 seconds"));
        m_mute->setIcon(th->glyph(s->muted ? Theme::Mute : Theme::Volume, 16, th->text2()));
        m_mute->setToolTip(s->muted ? tr("Unmute") : tr("Mute"));
        const bool live = s->duration <= 0;
        m_progressRow->setVisible(!live);
        if (!live && !m_seek->isSliderDown()) {
            m_seek->setValue(int(1000.0 * s->position / s->duration));
            m_pos->setText(clock(s->position));
            m_dur->setText(clock(s->duration));
        }
        if (!m_vol->isSliderDown()) { QSignalBlocker b(m_vol); m_vol->setValue(int((s->muted ? 0 : s->volume) * 100)); }
        // other sessions (switch which one the controls act on)
        while (auto* it = m_othersLay->takeAt(0)) { delete it->widget(); delete it; }
        const auto all = m_ctl->sessions();
        if (all.size() > 1) {
            auto* cap = new QLabel(tr("Also playing"), m_others);
            cap->setFont(th->uiFont(11, QFont::DemiBold));
            cap->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
            m_othersLay->addWidget(cap);
            for (const auto& o : all) {
                if (o.tab == m_tab || !o.tab) continue;
                auto* b = new QPushButton(m_others);
                b->setObjectName("Ghost");
                b->setCursor(Qt::PointingHandCursor);
                b->setIcon(o.tab->icon().isNull() ? th->glyph(Theme::Volume, 14, th->text2()) : o.tab->icon());
                b->setText(QFontMetrics(b->font()).elidedText((o.playing ? QString() : tr("Paused: ")) + (o.title.isEmpty() ? o.site : o.title),
                                                             Qt::ElideRight, 250));
                b->setStyleSheet("text-align:left;padding:4px 6px;");
                QPointer<BrowserTab> t = o.tab;
                connect(b, &QPushButton::clicked, this, [this, t] { if (t) m_ctl->select(t); });
                m_othersLay->addWidget(b);
            }
        }
        m_others->setVisible(all.size() > 1);
        if (isVisible()) adjustSize();
    }
protected:
    void hideEvent(QHideEvent* e) override { m_tick->stop(); FloatCard::hideEvent(e); }
private:
    MediaController* ctl_() const { return m_ctl; }
    QToolButton* iconButton(Theme::Glyph g, const QString& tip) {
        auto* b = new QToolButton(this);
        b->setObjectName("Chrome");
        b->setIcon(Theme::instance()->glyph(g, 16, Theme::instance()->text2()));
        b->setIconSize({16, 16});
        b->setFixedSize(30, 30);
        b->setToolTip(tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::TabFocus);
        return b;
    }
    MediaController* m_ctl;
    QPointer<BrowserTab> m_tab;
    QLabel *m_art, *m_title, *m_sub, *m_pos, *m_dur;
    QToolButton *m_go, *m_prev, *m_play, *m_next, *m_mute;
    QSlider *m_seek, *m_vol;
    QWidget* m_progressRow;
    QWidget* m_others;
    QVBoxLayout* m_othersLay;
    QTimer* m_tick;
};

// ===================================================================== controller
QWidget* MediaController::popover() const { return m_popover.data(); }

bool MediaController::enabledByUser() { return Database::setting("ui.enableMiniMediaPlayer", true).toBool(); }

MediaController::MediaController(QWidget* window) : QObject(window), m_window(window) {
    m_button = new QToolButton(window);
    m_button->setObjectName("Chrome");
    m_button->setFixedSize(28, 28);
    m_button->setIconSize({16, 16});
    m_button->setAutoRaise(true);
    m_button->setFocusPolicy(Qt::NoFocus);
    m_button->setAccessibleName(tr("Media controls"));
    m_button->hide();
    connect(m_button, &QToolButton::clicked, this, [this] {
        if (m_popover && (m_popover->isVisible() || m_popover->justClosed())) { m_popover->hide(); return; }
        openPopover(m_button);
    });
    connect(Theme::instance(), &Theme::changed, this, &MediaController::updateButton);
}

QList<MediaController::Session> MediaController::sessions() const {
    QList<Session> out;
    for (const auto& s : m_sessions) if (s.tab) out << s;
    std::sort(out.begin(), out.end(), [](const Session& a, const Session& b) {
        if (a.playing != b.playing) return a.playing;
        return a.lastPlayed > b.lastPlayed;
    });
    return out;
}

const MediaController::Session* MediaController::session(BrowserTab* tab) const {
    auto it = m_sessions.constFind(tab);
    return it == m_sessions.constEnd() ? nullptr : &it.value();
}

BrowserTab* MediaController::current() const {
    if (m_selected && m_sessions.contains(m_selected)) return m_selected;
    const auto all = sessions();
    return all.isEmpty() ? nullptr : all.first().tab.data();
}

void MediaController::select(BrowserTab* tab) {
    m_selected = tab;
    emit changed();
}

void MediaController::onState(BrowserTab* tab, const QJsonObject& st) {
    if (!tab) return;
    if (!st.value("hasMedia").toBool(true) || (!st.value("playing").toBool() && !m_sessions.contains(tab) && !tab->isPlayingAudio())) {
        // A page with no media, or paused media that never played here: no session.
        if (m_sessions.remove(tab)) { updateButton(); emit changed(); }
        return;
    }
    Session& s = m_sessions[tab];
    s.tab = tab;
    s.title = st.value("title").toString().trimmed();
    s.artist = st.value("artist").toString().trimmed();
    s.site = st.value("site").toString();
    if (s.site.startsWith("www.")) s.site = s.site.mid(4);
    s.artwork = st.value("artwork").toString();
    s.playing = st.value("playing").toBool();
    s.canNext = st.value("canNext").toBool();
    s.canPrev = st.value("canPrev").toBool();
    s.position = st.value("position").toDouble();
    s.duration = st.value("duration").toDouble(-1);
    s.volume = st.value("volume").toDouble(1);
    s.muted = st.value("muted").toBool() || (tab->view() && tab->view()->isMuted());
    if (s.playing) s.lastPlayed = QDateTime::currentMSecsSinceEpoch();
    // Artwork that the page itself declared (MediaSession metadata), fetched once, https only, small images only.
    const QUrl artUrl(s.artwork);
    if (!s.artwork.isEmpty() && artUrl.scheme() == "https" && !artCache().contains(s.artwork)) {
        static QNetworkAccessManager* nam = new QNetworkAccessManager(qApp);
        artCache().insert(s.artwork, QPixmap());
        QNetworkRequest req(artUrl);
        req.setMaximumRedirectsAllowed(3);
        auto* r = nam->get(req);
        const QString key = s.artwork;
        connect(r, &QNetworkReply::finished, this, [this, r, key] {
            r->deleteLater();
            if (r->error() != QNetworkReply::NoError) return;
            const QByteArray data = r->read(2 * 1024 * 1024);
            QPixmap pm;
            if (pm.loadFromData(data)) { artCache().insert(key, pm.scaled(176, 176, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)); emit changed(); }
        });
    }
    updateButton();
    emit changed();
}

void MediaController::onAudio(BrowserTab* tab, bool audible) {
    if (!tab) return;
    if (audible) {
        if (!m_sessions.contains(tab)) { Session s; s.tab = tab; s.title = tab->title(); s.site = tab->url().host(); m_sessions.insert(tab, s); }
        m_sessions[tab].playing = true;
        m_sessions[tab].lastPlayed = QDateTime::currentMSecsSinceEpoch();
        updateButton();
        emit changed();
    }
    query(tab);          // titles, artwork, position and whether the page still has media
}

void MediaController::tabClosed(BrowserTab* tab) {
    if (m_selected == tab) m_selected = nullptr;
    if (m_sessions.remove(tab)) { updateButton(); emit changed(); }
}

void MediaController::refreshAll() {
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (!it->tab) { it = m_sessions.erase(it); continue; }
        query(it->tab);
        ++it;
    }
    updateButton();
}

void MediaController::query(BrowserTab* tab) {
    WebView* v = tab ? tab->view() : nullptr;
    if (!v) {                                    // asleep or closed: no media left in it
        if (m_sessions.remove(tab)) { updateButton(); emit changed(); }
        return;
    }
    QPointer<BrowserTab> tp(tab);
    v->executeScript("window.__sbMedia ? JSON.stringify(window.__sbMedia.state()) : ''", [this, tp](const QString& json) {
        if (!tp) return;
        const QString text = com::decodeScriptResult(json).toString();
        if (text.isEmpty()) return;
        onState(tp, QJsonDocument::fromJson(text.toUtf8()).object());
    });
}

void MediaController::run(BrowserTab* tab, const QString& js, bool refreshAfter) {
    if (!tab) tab = current();
    if (!tab || !tab->view()) return;
    tab->view()->executeScript("window.__sbMedia && window.__sbMedia." + js);
    if (refreshAfter) { QPointer<BrowserTab> tp(tab); QTimer::singleShot(250, this, [this, tp] { if (tp) query(tp); }); }
}

void MediaController::togglePlay(BrowserTab* tab) {
    if (!tab) tab = current();
    if (auto it = m_sessions.find(tab); it != m_sessions.end()) { it->playing = !it->playing; emit changed(); updateButton(); }
    run(tab, "toggle()");
}
void MediaController::next(BrowserTab* tab) { run(tab, "next()"); }
void MediaController::previous(BrowserTab* tab) { run(tab, "previous()"); }
void MediaController::seek(double seconds, BrowserTab* tab) { run(tab, QStringLiteral("seek(%1)").arg(seconds, 0, 'f', 2)); }
void MediaController::setVolume(double v, BrowserTab* tab) { run(tab, QStringLiteral("setVolume(%1)").arg(v, 0, 'f', 2), false); }
void MediaController::setMuted(bool on, BrowserTab* tab) {
    if (!tab) tab = current();
    // Page-level mute for <audio>/<video>; the tab-level WebView2 mute covers Web Audio the page doesn't expose.
    run(tab, QStringLiteral("setMuted(%1)").arg(on ? "true" : "false"));
    if (tab && tab->view()) tab->view()->setMuted(on);
}

void MediaController::openPopover(QWidget* anchor) {
    if (!hasSessions()) return;
    if (!m_popover) m_popover = new MediaPopover(m_window, this);
    refreshAll();
    m_popover->openFor(anchor ? anchor : m_button, windowRect ? windowRect() : QRect());
}

void MediaController::updateButton() {
    auto* th = Theme::instance();
    BrowserTab* t = current();
    const auto* s = session(t);
    const bool playing = s && s->playing;
    m_button->setIcon(th->glyph(playing ? Theme::Volume : Theme::Pause, 16, playing ? th->accent() : th->text2()));
    m_button->setToolTip(s ? (playing ? tr("Playing: %1").arg(s->title.isEmpty() ? s->site : s->title)
                                      : tr("Paused: %1").arg(s->title.isEmpty() ? s->site : s->title))
                           : QString());
    const bool want = hasSessions();
    if (want != m_wasVisible) { m_wasVisible = want; emit visibilityChanged(); }
}

} // namespace sb
