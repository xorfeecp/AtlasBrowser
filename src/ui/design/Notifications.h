#pragma once
#include "ui/Popovers.h"
#include <QBoxLayout>
#include <QList>
#include <QPointer>
#include <QTimer>
#include <functional>

namespace sb {

// In-browser notifications (never Windows toasts): cards stacked at the top-right of the page area, above the
// WebView2 surface (each card is its own top-level window, like every Atlas popover).
struct Notice {
    enum Kind { Info, Success, Warning, Performance, Update, Restart };
    struct Action {
        QString label;
        bool primary = false;
        std::function<void()> run;
    };
    QString id;                 // a notice with the same id replaces the previous one
    Kind kind = Info;
    QString title;
    QString text;
    QList<Action> actions;
    int timeoutMs = 0;          // 0 = stays until acted on or closed
    std::function<void()> onClose;   // the X button
};

class NoticeCard;

class NotificationCenter : public QObject {
    Q_OBJECT
public:
    explicit NotificationCenter(QWidget* window);
    void post(const Notice& n);
    void dismiss(const QString& id);
    bool isShowing(const QString& id) const;
    QList<NoticeCard*> visibleCards() const;
    std::function<QRect()> anchorRect;      // global rect of the page area (cards sit 12px inside its top-right)
    void relayout();

protected:
    bool eventFilter(QObject* o, QEvent* e) override;

private:
    QWidget* m_window;
    QList<QPointer<NoticeCard>> m_cards;
    bool m_relayoutQueued = false;
    void queueRelayout();
};

class NoticeCard : public FloatCard {
    Q_OBJECT
public:
    NoticeCard(QWidget* owner, const Notice& n);
    QString id() const { return m_id; }
    void closeAnimated();
    // Empty when every text and button is fully inside the card and nothing overlaps; else what is cut (tests).
    QString clipReport() const;
    // Width that shows every label whole: the measured buttons row, stacked when even maxW can't hold it in one line.
    int widthFor(int preferred, int maxW);
signals:
    void closed();
    void needsLayout();          // its text or style changed size: the center measures it again
protected:
    void paintEvent(QPaintEvent*) override;
    bool event(QEvent* e) override;
private:
    QString m_id;
    Notice::Kind m_kind;
    QBoxLayout* m_btns = nullptr;
    QTimer m_timer;
};

} // namespace sb
