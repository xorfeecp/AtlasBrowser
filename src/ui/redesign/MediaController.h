#pragma once
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QToolButton>
#include <functional>

class QLabel;
class QSlider;
class QVBoxLayout;
class QTimer;

namespace sb {

class BrowserTab;
class MediaPopover;

// Media sessions: one per tab that plays (or played and is paused) audio or video.
//
// The controller replaces the old "Mini Media Player" card / pill. It owns no space in the window: a single 28px
// toolbar button appears while a session exists, and a click opens a small popover with the title, the site,
// artwork, play / pause, previous / next, progress and volume. Every command goes to the session's own tab, so
// switching tabs never touches playback. WebView2's own Windows media integration (media keys, the Windows media
// flyout) stays as it is: Atlas never intercepts those keys.
class MediaController : public QObject {
    Q_OBJECT
public:
    struct Session {
        QPointer<BrowserTab> tab;
        QString title, artist, site, artwork;
        bool playing = false, canNext = false, canPrev = false, muted = false;
        double position = 0, duration = -1, volume = 1;
        qint64 lastPlayed = 0;
    };

    explicit MediaController(QWidget* window);
    QToolButton* button() const { return m_button; }

    void onState(BrowserTab* tab, const QJsonObject& state);   // "media" web message from the page
    void onAudio(BrowserTab* tab, bool audible);                // WebView2 IsDocumentPlayingAudio
    void tabClosed(BrowserTab* tab);
    void refreshAll();                                          // re-read every session (popover open)

    bool hasSessions() const { return !m_sessions.isEmpty(); }
    QList<Session> sessions() const;                            // most recent first
    BrowserTab* current() const;                                // the session the controls act on
    void select(BrowserTab* tab);
    const Session* session(BrowserTab* tab) const;

    // Commands for one session (default: current()).
    void togglePlay(BrowserTab* tab = nullptr);
    void next(BrowserTab* tab = nullptr);
    void previous(BrowserTab* tab = nullptr);
    void seek(double seconds, BrowserTab* tab = nullptr);
    void setVolume(double v, BrowserTab* tab = nullptr);
    void setMuted(bool on, BrowserTab* tab = nullptr);

    void openPopover(QWidget* anchor);                          // anchor: the button, or the overflow menu button
    std::function<QRect()> windowRect;                          // keep the popover inside this (global) rectangle
    static bool enabledByUser();                                // Settings: "Media controls in the toolbar"
    QWidget* popover() const;                                   // for the CI smoke test

signals:
    void changed();                                             // sessions added / removed / state changed
    void visibilityChanged();                                   // the toolbar button appeared or went away
    void jumpToTab(BrowserTab* tab);

private:
    void run(BrowserTab* tab, const QString& js, bool refreshAfter = true);
    void query(BrowserTab* tab);
    void updateButton();
    QWidget* m_window;
    QToolButton* m_button;
    QHash<BrowserTab*, Session> m_sessions;
    QPointer<BrowserTab> m_selected;
    QPointer<MediaPopover> m_popover;
    bool m_wasVisible = false;
};

} // namespace sb
