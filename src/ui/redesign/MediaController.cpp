#include "ui/redesign/MediaController.h"
#include "core/ComUtil.h"
#include "core/WebView.h"
#include "features/FaviconCache.h"
#include "storage/Database.h"
#include "ui/BrowserTab.h"
#include "ui/Popovers.h"
#include "ui/Theme.h"
#include "ui/redesign/ToolbarPill.h"
#include <QMouseEvent>
#include <QToolButton>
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
namespace {
// Square thumbnail: the page's artwork, else its icon on a soft tile; a small site badge in the corner.
QPixmap thumb(const MediaController::Session& s, int px, qreal dpr) {
    auto* th = Theme::instance();
    const QPixmap art = artCache().value(s.artwork);
    QPixmap out(int(px * dpr), int(px * dpr));
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    const QIcon ic = s.tab ? s.tab->icon() : QIcon();
    if (!art.isNull()) {
        p.drawPixmap(0, 0, rounded(art, px, dpr));
        if (!ic.isNull()) {                               // site badge, bottom-left
            const int b = px / 3;
            p.setPen(Qt::NoPen);
            p.setBrush(th->palette().surface);
            p.drawRoundedRect(QRectF(2, px - b - 2, b, b), 4, 4);
            ic.paint(&p, QRect(4, px - b, b - 4, b - 4));
        }
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(th->palette().fill);
        p.drawRoundedRect(QRectF(0, 0, px, px), 8, 8);
        const int i = px / 2;
        (ic.isNull() ? th->glyph(Theme::Music, i, th->text2()) : ic).paint(&p, QRect((px - i) / 2, (px - i) / 2, i, i));
    }
    return out;
}

// One row of the session list: thumbnail, title, "Site · Tab 3", and its own play / pause.
class SessionRow : public QAbstractButton {
public:
    SessionRow(QWidget* parent) : QAbstractButton(parent) { setCursor(Qt::PointingHandCursor); setFixedHeight(56); }
    MediaController::Session s;
    QString where;
    bool selected = false;
    std::function<void()> onToggle;
protected:
    void paintEvent(QPaintEvent*) override {
        auto* th = Theme::instance();
        const auto& pal = th->palette();
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        if (selected) { QColor b = pal.accent; b.setAlpha(140); p.setPen(QPen(b, 1)); p.setBrush(pal.accentSoft); }
        else { p.setPen(Qt::NoPen); p.setBrush(underMouse() ? pal.hover : Qt::transparent); }
        p.drawRoundedRect(r, 10, 10);
        p.drawPixmap(8, 8, thumb(s, 40, devicePixelRatioF()));
        const QRectF text(58, 8, width() - 58 - 48, 40);
        p.setPen(pal.text);
        p.setFont(th->uiFont(13, QFont::DemiBold));
        const QString title = s.title.isEmpty() ? s.site : s.title;
        p.drawText(text.adjusted(0, 0, 0, -20), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(p.font()).elidedText(title, Qt::ElideRight, int(text.width())));
        p.setPen(pal.muted);
        p.setFont(th->uiFont(12));
        p.drawText(text.adjusted(0, 20, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(p.font()).elidedText(s.site + QStringLiteral(" · ") + where, Qt::ElideRight, int(text.width())));
        const QRectF btn(width() - 42, (height() - 30) / 2.0, 30, 30);
        if (selected && s.playing) {
            Theme::drawGlyph(p, Theme::AudioLines, btn.adjusted(6, 6, -6, -6), pal.accent);
        } else {
            p.setPen(QPen(pal.hairline, 1));
            p.setBrush(pal.surface);
            p.drawEllipse(btn);
            Theme::drawGlyph(p, s.playing ? Theme::Pause : Theme::Play, btn.adjusted(8, 8, -8, -8), pal.text);
        }
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        const QRectF btn(width() - 42, (height() - 30) / 2.0, 30, 30);
        if (onToggle && btn.contains(e->position()) && !(selected && s.playing)) { onToggle(); return; }
        QAbstractButton::mouseReleaseEvent(e);
    }
};
} // namespace

class MediaPopover : public FloatCard {
public:
    MediaPopover(QWidget* window, MediaController* ctl) : FloatCard(window, 340, true), m_ctl(ctl) {
        auto* th = Theme::instance();
        setCardMargins(14, 14, 14, 14);
        body()->setSpacing(10);
        // Session list (only with two or more): "Media · 2 playing"
        m_list = new QWidget(this);
        auto* ll = new QVBoxLayout(m_list);
        ll->setContentsMargins(0, 0, 0, 0);
        ll->setSpacing(4);
        auto* head = new QHBoxLayout;
        auto* titles = new QVBoxLayout;
        titles->setSpacing(0);
        m_listTitle = new QLabel(tr("Media"), m_list);
        m_listTitle->setFont(th->uiFont(15, QFont::DemiBold));
        m_listSub = new QLabel(m_list);
        m_listSub->setFont(th->uiFont(12));
        titles->addWidget(m_listTitle);
        titles->addWidget(m_listSub);
        head->addLayout(titles, 1);
        auto* close = iconButton(Theme::Close, tr("Close"));
        connect(close, &QToolButton::clicked, this, &QWidget::hide);
        head->addWidget(close, 0, Qt::AlignTop);
        ll->addLayout(head);
        m_rows = new QVBoxLayout;
        m_rows->setSpacing(4);
        ll->addLayout(m_rows);
        auto* line = new QFrame(m_list);
        line->setFixedHeight(1);
        line->setObjectName("Hairline");
        line->setStyleSheet(QString("background:%1;").arg(th->hairline().name(QColor::HexArgb)));
        ll->addSpacing(4);
        ll->addWidget(line);
        body()->addWidget(m_list);
        // Now playing: artwork | title / site · tab | open tab
        auto* top = new QHBoxLayout;
        top->setSpacing(12);
        m_art = new QLabel(this);
        m_art->setFixedSize(52, 52);
        top->addWidget(m_art);
        auto* text = new QVBoxLayout;
        text->setSpacing(2);
        m_title = new QLabel(this);
        m_title->setFont(th->uiFont(14, QFont::DemiBold));
        m_sub = new QLabel(this);
        m_sub->setFont(th->uiFont(12));
        text->addStretch(1);
        text->addWidget(m_title);
        text->addWidget(m_sub);
        text->addStretch(1);
        top->addLayout(text, 1);
        m_go = iconButton(Theme::ExternalLink, tr("Go to the tab"));
        top->addWidget(m_go, 0, Qt::AlignTop);
        body()->addLayout(top);
        // progress
        m_progressRow = new QWidget(this);
        auto* prog = new QHBoxLayout(m_progressRow);
        prog->setContentsMargins(0, 0, 0, 0);
        prog->setSpacing(10);
        m_seek = new QSlider(Qt::Horizontal, m_progressRow);
        m_seek->setRange(0, 1000);
        m_time = new QLabel(m_progressRow);
        m_time->setFont(th->uiFont(12));
        prog->addWidget(m_seek, 1);
        prog->addWidget(m_time);
        body()->addWidget(m_progressRow);
        // transport: [ ] prev (play) next [repeat]
        auto* row = new QHBoxLayout;
        row->setSpacing(0);
        m_repeat = iconButton(Theme::Repeat, tr("Repeat"));
        m_repeat->setCheckable(true);
        m_prev = iconButton(Theme::SkipBack, tr("Previous"));
        m_play = iconButton(Theme::Pause, tr("Pause"));
        m_play->setObjectName("MediaPlay");
        m_play->setFixedSize(44, 44);
        m_play->setIconSize({20, 20});
        m_play->setStyleSheet(QString("QToolButton#MediaPlay{background:%1;border:none;border-radius:22px;}"
                                      "QToolButton#MediaPlay:hover{background:%2;}")
                                  .arg(th->accentSoft().name(QColor::HexArgb), th->palette().selected.name(QColor::HexArgb)));
        m_next = iconButton(Theme::SkipForward, tr("Next"));
        row->addSpacing(30);
        row->addStretch(2);
        row->addWidget(m_prev);
        row->addStretch(1);
        row->addWidget(m_play);
        row->addStretch(1);
        row->addWidget(m_next);
        row->addStretch(2);
        row->addWidget(m_repeat);
        body()->addLayout(row);
        // volume
        auto* vol = new QHBoxLayout;
        vol->setSpacing(10);
        m_mute = iconButton(Theme::Volume, tr("Mute"));
        m_vol = new QSlider(Qt::Horizontal, this);
        m_vol->setRange(0, 100);
        vol->addWidget(m_mute);
        vol->addWidget(m_vol, 1);
        body()->addLayout(vol);

        connect(m_play, &QToolButton::clicked, this, [this] { m_ctl->togglePlay(m_tab); });
        connect(m_next, &QToolButton::clicked, this, [this] { m_ctl->next(m_tab); });
        connect(m_prev, &QToolButton::clicked, this, [this] { m_ctl->previous(m_tab); });
        connect(m_repeat, &QToolButton::clicked, this, [this](bool on) { m_ctl->setLoop(on, m_tab); });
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
        connect(m_ctl, &MediaController::changed, this, [this] { if (isVisible()) refresh(); });
    }
    void openFor(QWidget* anchor, const QRect& bounds) {
        refresh();
        adjustSize();
        const QRect a(anchor->mapToGlobal(QPoint(0, 0)), anchor->size());
        const int pad = 14;                              // FloatCard shadow margin
        const int cardW = width() - 2 * pad;
        QPoint card(a.center().x() - cardW / 2, a.bottom() + 8);
        if (bounds.isValid()) {                          // stay inside the browser window
            card.setX(std::clamp(card.x(), bounds.left() + 6, std::max(bounds.left() + 6, bounds.right() - cardW - 6)));
            card.setY(std::min(card.y(), std::max(bounds.top() + 6, bounds.bottom() - (height() - 2 * pad) - 6)));
        }
        m_arrowX = a.center().x() - (card.x() - pad);    // arrow under the button, in this widget's coordinates
        showAt(card);
        m_tick->start();
    }
    void refresh() {
        auto* th = Theme::instance();
        const auto& pal = th->palette();
        m_tab = m_ctl->current();
        const auto* s = m_ctl->session(m_tab);
        if (!s) { hide(); return; }
        const auto all = m_ctl->sessions();
        const auto where = [this](BrowserTab* t) { return m_ctl->describeTab ? m_ctl->describeTab(t) : QString(); };
        // list
        m_list->setVisible(all.size() > 1);
        if (all.size() > 1) {
            int playing = 0;
            for (const auto& o : all) playing += o.playing ? 1 : 0;
            m_listSub->setText(playing ? tr("%n playing", "", playing) : tr("%n paused", "", int(all.size())));
            m_listSub->setStyleSheet(QString("color:%1;").arg(pal.muted.name()));
            // deleteLater: the row that was just clicked may be the one being replaced
            while (auto* it = m_rows->takeAt(0)) { if (auto* w = it->widget()) { w->hide(); w->deleteLater(); } delete it; }
            for (const auto& o : all) {
                auto* r = new SessionRow(m_list);
                r->s = o;
                r->where = where(o.tab);
                r->selected = o.tab == m_tab;
                QPointer<BrowserTab> t = o.tab;
                connect(r, &QAbstractButton::clicked, this, [this, t] { if (t) m_ctl->select(t); });
                r->onToggle = [this, t] { if (t) m_ctl->togglePlay(t); };
                m_rows->addWidget(r);
            }
        }
        // now playing
        const QFontMetrics fm(m_title->font());
        m_title->setText(fm.elidedText(s->title.isEmpty() ? tr("Untitled media") : s->title, Qt::ElideRight, 210));
        m_title->setToolTip(s->title);
        QString sub = s->artist.isEmpty() ? s->site : s->artist + QStringLiteral(" · ") + s->site;
        if (const QString w = where(m_tab); !w.isEmpty()) sub += QStringLiteral(" · ") + w;
        m_sub->setText(QFontMetrics(m_sub->font()).elidedText(sub, Qt::ElideRight, 210));
        m_sub->setStyleSheet(QString("color:%1;").arg(pal.muted.name()));
        m_time->setStyleSheet(QString("color:%1;").arg(pal.text2.name()));
        m_art->setPixmap(thumb(*s, 52, devicePixelRatioF()));
        m_play->setIcon(th->glyph(s->playing ? Theme::Pause : Theme::Play, 20, pal.accent));
        m_play->setToolTip(s->playing ? tr("Pause") : tr("Play"));
        m_prev->setToolTip(s->canPrev ? tr("Previous track") : tr("Back 10 seconds"));
        m_next->setToolTip(s->canNext ? tr("Next track") : tr("Forward 10 seconds"));
        m_repeat->setChecked(s->loop);
        m_repeat->setIcon(th->glyph(Theme::Repeat, 16, s->loop ? pal.accent : pal.text2));
        m_repeat->setToolTip(s->loop ? tr("Repeat is on") : tr("Repeat"));
        m_mute->setIcon(th->glyph(s->muted ? Theme::Mute : Theme::Volume, 16, pal.text2));
        m_mute->setToolTip(s->muted ? tr("Unmute") : tr("Mute"));
        const bool live = s->duration <= 0;
        m_progressRow->setVisible(!live);
        if (!live && !m_seek->isSliderDown()) {
            QSignalBlocker b(m_seek);
            m_seek->setValue(int(1000.0 * s->position / s->duration));
            m_time->setText(clock(s->position) + QStringLiteral(" / ") + clock(s->duration));
        }
        if (!m_vol->isSliderDown()) { QSignalBlocker b(m_vol); m_vol->setValue(int((s->muted ? 0 : s->volume) * 100)); }
        if (isVisible()) adjustSize();
    }
protected:
    void hideEvent(QHideEvent* e) override { m_tick->stop(); FloatCard::hideEvent(e); }
    void paintEvent(QPaintEvent* e) override {
        FloatCard::paintEvent(e);
        // small arrow pointing at the toolbar button
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto& pal = Theme::instance()->palette();
        const QRectF c = cardRect();
        const qreal x = std::clamp(qreal(m_arrowX), c.left() + 20, c.right() - 20);
        QPolygonF tri;
        tri << QPointF(x - 7, c.top() + 0.5) << QPointF(x, c.top() - 6.5) << QPointF(x + 7, c.top() + 0.5);
        p.setPen(QPen(Theme::instance()->dark() ? pal.hairline.lighter(130) : pal.hairline, 1));
        p.setBrush(pal.surface);
        p.drawPolygon(tri);
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(x - 6, c.top() + 0.2, 12, 1.4));     // hide the card's top border under the arrow
    }
private:
    QToolButton* iconButton(Theme::Glyph g, const QString& tip) {
        auto* b = new QToolButton(this);
        b->setObjectName("Chrome");
        b->setIcon(Theme::instance()->glyph(g, 16, Theme::instance()->text2()));
        b->setIconSize({16, 16});
        b->setFixedSize(32, 32);
        b->setToolTip(tip);
        b->setAccessibleName(tip);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::TabFocus);
        return b;
    }
    MediaController* m_ctl;
    QPointer<BrowserTab> m_tab;
    QWidget* m_list;
    QLabel *m_listTitle, *m_listSub;
    QVBoxLayout* m_rows;
    QLabel *m_art, *m_title, *m_sub, *m_time;
    QToolButton *m_go, *m_prev, *m_play, *m_next, *m_mute, *m_repeat;
    QSlider *m_seek, *m_vol;
    QWidget* m_progressRow;
    QTimer* m_tick;
    int m_arrowX = 0;
};

// ===================================================================== controller
QWidget* MediaController::popover() const { return m_popover.data(); }
QAbstractButton* MediaController::button() const { return m_button; }

bool MediaController::enabledByUser() { return Database::setting("ui.enableMiniMediaPlayer", true).toBool(); }

MediaController::MediaController(QWidget* window) : QObject(window), m_window(window) {
    m_button = new ToolbarPill(Theme::Music, QString(), window);
    m_button->setAccessibleName(tr("Media controls"));
    m_button->hide();
    connect(m_button, &QAbstractButton::clicked, this, [this] {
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
    s.loop = st.value("loop").toBool();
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

void MediaController::pageNavigated(BrowserTab* tab) {
    if (!tab || !m_sessions.contains(tab)) return;
    // A new document replaced the one that played: ask again once its scripts are in (the old session must not linger).
    QPointer<BrowserTab> tp(tab);
    QTimer::singleShot(400, this, [this, tp] { if (tp) query(tp); });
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
        if (text.isEmpty()) {                    // no media API in this document (a new page, an error page): no session
            if (!tp->isPlayingAudio() && m_sessions.remove(tp)) { if (m_selected == tp) m_selected = nullptr; updateButton(); emit changed(); }
            return;
        }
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

void MediaController::setLoop(bool on, BrowserTab* tab) { run(tab, QStringLiteral("setLoop(%1)").arg(on ? "true" : "false")); }

void MediaController::openPopover(QWidget* anchor) {
    if (!hasSessions()) return;
    if (!m_popover) m_popover = new MediaPopover(m_window, this);
    refreshAll();
    m_popover->openFor(anchor ? anchor : m_button, windowRect ? windowRect() : QRect());
}

void MediaController::updateButton() {
    BrowserTab* t = current();
    const auto* s = session(t);
    bool anyPlaying = false;
    for (const auto& o : m_sessions) anyPlaying |= o.playing;
    m_button->setActive(anyPlaying || (m_popover && m_popover->isVisible()));
    m_button->setDot(anyPlaying);
    m_button->setToolTip(s ? (s->playing ? tr("Playing: %1").arg(s->title.isEmpty() ? s->site : s->title)
                                         : tr("Paused: %1").arg(s->title.isEmpty() ? s->site : s->title))
                           : QString());
    const bool want = hasSessions();
    if (want != m_wasVisible) { m_wasVisible = want; emit visibilityChanged(); }
}

} // namespace sb
