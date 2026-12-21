#pragma once
#include <QDialog>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QWidget>

class QLineEdit;
class QPushButton;
class QVBoxLayout;

namespace sb {

// Translucent slate backdrop (rgba(15,23,42,.20)) laid over the main window while any modal surface is open.
// It is a separate top-level window because the WebView2 pages are native child windows that Qt widgets can't cover.
class Scrim : public QWidget {
    Q_OBJECT
public:
    static void acquire(QWidget* owner, QObject* who);   // owner: any widget inside the main window
    static void release(QObject* who);
    // Shows the scrim for every QDialog shown with a parent (Settings, Space dialog, import, custom modals).
    static void autoTrackDialogs();
protected:
    void paintEvent(QPaintEvent*) override;
private:
    Scrim();
    static Scrim* instance();
    bool eventFilter(QObject*, QEvent*) override;
    void syncGeometry();
    QPointer<QWidget> m_owner;
    QSet<QObject*> m_holders;
};

// Frameless, translucent-backed dialog: white 14px card, 1px hairline, soft elevation shadow.
class CustomModalDialog : public QDialog {
    Q_OBJECT
public:
    struct Field { QString label; QString value; QString placeholder; };

    explicit CustomModalDialog(QWidget* parent, const QString& title, const QString& subtitle = {});
    QVBoxLayout* body() const { return m_body; }
    // Adds Cancel + primary buttons. `danger` paints the primary red.
    void setButtons(const QString& okText, bool danger = false, bool showCancel = true);
    void setCardWidth(int w);

    static QString getText(QWidget* parent, const QString& title, const QString& label, const QString& def = {},
                           bool* ok = nullptr, const QString& okText = QString());
    // Several labelled fields; returns false when cancelled. `values` receives one string per field.
    static bool getFields(QWidget* parent, const QString& title, const QString& subtitle, const QList<Field>& fields,
                          QStringList* values, const QString& okText = QString());
    static bool question(QWidget* parent, const QString& title, const QString& text,
                         const QString& okText = QString(), bool danger = false);
    static void info(QWidget* parent, const QString& title, const QString& text);

protected:
    void showEvent(QShowEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;

private:
    QWidget* m_card = nullptr;
    QVBoxLayout* m_body = nullptr;
    QPoint m_dragFrom;
    int m_cardWidth = 380;
};

} // namespace sb
