#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>

namespace sb {

// Measures how the UI thread feels: every stretch of work between two idle moments of the event loop (awake ->
// aboutToBlock) is one "busy span". A span longer than a frame (16.7 ms at 60 Hz) is a frame the user sees drop.
// It also times paint events per top-level window. Used by the smoke run (SmokeFeel) and by the in-app recorder
// (Settings › Performance › Record), so the user's PC and CI report the same numbers.
class FrameProbe : public QObject {
    Q_OBJECT
public:
    explicit FrameProbe(QObject* parent = nullptr);
    ~FrameProbe() override;
    void start();
    void stop();
    bool running() const { return m_running; }
    void mark(const QString& label);          // starts a new section (interaction) in the recording
    // For the in-app recorder: sections follow what the person is doing (resizing, typing, scrolling, dragging,
    // clicking, idle), judged from the input events that reach Atlas.
    void setAutoLabels(bool on) { m_auto = on; }

    struct Stats {
        int spans = 0;               // busy stretches
        double wallMs = 0;           // section length
        double busyMs = 0;           // UI thread busy in total
        double maxMs = 0, p95Ms = 0, p50Ms = 0;
        int longFrames = 0;          // spans over 16.7 ms
        int veryLong = 0;            // spans over 50 ms (a visible hitch)
        int paints = 0;
        double paintMs = 0;          // time spent inside paint events
        QString slowestPaint;        // widget class that took longest to paint
    };
    Stats stats(const QString& label) const;
    QStringList labels() const { return m_order; }
    QString summary(const QString& label) const;      // one line, for reports
    QString topCosts(const QString& label, int n) const;   // where the UI thread's time went: receiver + event, self time

    // Event timing, called by AtlasApplication::notify while a probe runs. Self time: nested events are subtracted.
    static inline FrameProbe* s_active = nullptr;
    static void eventBegin();
    // The receiver's class and name are read before the event is delivered: a handler may delete the receiver
    // (deleteLater, a closed window), so nothing may touch it afterwards.
    static void eventEnd(const char* className, const QString& objectName, int type);
    QJsonObject toJson() const;

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    struct Section { QVector<double> spans; double wallMs = 0; qint64 startedNs = 0; int paints = 0; double paintMs = 0;
                     QHash<QString, double> paintBy; QHash<QString, double> costBy; };
    void closeSection();
    void chargePaint(qint64 nowNs);
    bool m_auto = false;
    qint64 m_lastInput = 0;
    QString m_lastPaintObjClass;
    qint64 m_lastPaintAt = 0;
    bool m_running = false;
    QElapsedTimer m_clock;
    qint64 m_busySince = -1;
    QString m_current;
    QStringList m_order;
    QHash<QString, Section> m_sections;
    QMetaObject::Connection m_awake, m_block;
};

} // namespace sb
