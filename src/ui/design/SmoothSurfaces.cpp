#include "ui/design/SmoothSurfaces.h"
#include "app/Edition.h"
#include "ui/Controls.h"
#include "ui/Theme.h"
#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QOperatingSystemVersion>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include <windows.h>
#include <dwmapi.h>

namespace sb {

namespace {
using Fn = std::function<QColor()>;

QColor clear() { return QColor(Qt::transparent); }

// Widgets whose look the theme sheet gives them, by class and object name. Anything else is left alone.
bool exactly(const QObject* o, const char* cls) { return qstrcmp(o->metaObject()->className(), cls) == 0; }

bool themed(QWidget* w) {
    // A local style sheet that sets its own background paints its own way; one that only sets padding or alignment
    // still gets the theme's surface.
    if (w->styleSheet().contains(QLatin1String("background"))) return false;
    if (w->property("noSmoothSurface").toBool()) return false;
    return true;
}

void installFor(QWidget* w) {
    auto* th = Theme::instance();
    const QString name = w->objectName();
    QPointer<QWidget> pw(w);
    RoundedSurface::Style st;

    if (exactly(w, "QPushButton")) {
        auto* b = static_cast<QPushButton*>(w);
        QPointer<QPushButton> pb(b);
        auto hovered = [pb] { return pb && pb->isEnabled() && pb->underMouse(); };
        auto down = [pb] { return pb && pb->isDown(); };
        if (name == QLatin1String("Primary")) {
            st.radius = [] { return qreal(EditionManager::instance()->is(Edition::Minimal) ? 16 : Theme::instance()->metrics().radiusMd); };
            st.fill = [pb, hovered, down] {
                auto* t = Theme::instance();
                if (pb && !pb->isEnabled()) return t->fillHover();
                return (hovered() || down()) ? t->palette().accentHover : t->accent();
            };
        } else if (name == QLatin1String("Secondary")) {
            st.radius = [] { return qreal(Theme::instance()->metrics().radiusMd); };
            st.fill = [hovered, down] { auto* t = Theme::instance(); return (hovered() || down()) ? t->fill() : t->surface(); };
            st.border = [] { return Theme::instance()->hairline(); };
        } else if (name == QLatin1String("Ghost") || name == QLatin1String("Flat")) {
            st.radius = [name] { return qreal(name == QLatin1String("Flat") ? 8 : Theme::instance()->metrics().radiusMd); };
            st.fill = [hovered, down] { return (hovered() || down()) ? Theme::instance()->fill() : clear(); };
        } else if (name == QLatin1String("Danger")) {
            st.radius = [] { return qreal(Theme::instance()->metrics().radiusMd); };
            st.fill = [hovered] { auto* t = Theme::instance(); return hovered() ? t->palette().danger.darker(108) : t->palette().danger; };
        } else if (name == QLatin1String("Chip")) {
            st.radius = [] { return 13.0; };
            st.fill = [pb, hovered] {
                auto* t = Theme::instance();
                if (pb && pb->isChecked()) return t->accentSoft();
                return hovered() ? t->fillHover() : t->fill();
            };
            st.border = [pb] { return pb && pb->isChecked() ? Theme::instance()->accent() : clear(); };
        } else if (name == QLatin1String("NavItem")) {
            st.radius = [] { return 8.0; };
            st.fill = [pb, hovered] {
                auto* t = Theme::instance();
                if (pb && pb->isChecked()) return t->palette().track;
                return hovered() ? t->fill() : clear();
            };
        } else if (name == QLatin1String("BoostZap")) {
            st.radius = [] { return 8.0; };
            st.fill = [hovered] { auto* t = Theme::instance(); return hovered() ? t->fillHover() : t->fill(); };
            st.border = [] { return Theme::instance()->hairline(); };
        } else if (name.isEmpty()) {
            // A dialog's default button turns accent (the sheet's :default rule gives it white text), and that can
            // change while the dialog is open, so it is read at paint time.
            st.radius = [pb] { return pb && pb->isDefault() ? 16.0 : 8.0; };
            st.fill = [pb, hovered, down] {
                auto* t = Theme::instance();
                if (pb && pb->isDefault()) {
                    if (!pb->isEnabled()) return t->fillHover();
                    return (hovered() || down()) ? t->palette().accentHover : t->accent();
                }
                return (hovered() || down()) ? t->fillHover() : t->fill();
            };
        } else {
            return;                                   // a named button the sheet doesn't style
        }
    } else if (exactly(w, "QToolButton")) {
        auto* b = static_cast<QToolButton*>(w);
        QPointer<QToolButton> pb(b);
        if (name == QLatin1String("Chrome") || name == QLatin1String("PinnedTab")) {
            st.radius = [] { return 8.0; };
            const bool pinned = name == QLatin1String("PinnedTab");
            st.fill = [pb, pinned] {
                auto* t = Theme::instance();
                if (!pb || !pb->isEnabled()) return clear();
                if (pinned && pb->isChecked()) return t->selected();
                if (pb->isDown()) return t->fillHover();
                return pb->underMouse() ? t->fill() : clear();
            };
            if (pinned) st.border = [pb] { return pb && pb->isChecked() ? Theme::instance()->hairline() : clear(); };
        } else if (name == QLatin1String("WinClose")) {
            st.radius = [] { return 8.0; };
            st.fill = [pb] {
                if (!pb) return clear();
                if (pb->isDown()) return QColor("#FECACA");
                return pb->underMouse() ? QColor("#FEE2E2") : clear();
            };
        } else {
            return;
        }
    } else if (qobject_cast<QFrame*>(w) && (name == QLatin1String("Card") || name == QLatin1String("SettingsCard")
                                             || name == QLatin1String("RdCard") || name == QLatin1String("RdCardSoft"))) {
        const bool soft = name == QLatin1String("SettingsCard") || name == QLatin1String("RdCardSoft");
        const bool big = name == QLatin1String("Card");
        st.radius = [big, name] {
            if (big) return 14.0;
            if (name == QLatin1String("SettingsCard")) return 12.0;
            return qreal(Theme::instance()->metrics().radiusLg);
        };
        st.fill = [soft] { auto* t = Theme::instance(); return soft ? t->palette().card : t->surface(); };
        st.border = [] { return Theme::instance()->hairline(); };
    } else if (exactly(w, "QLabel") && name == QLatin1String("Badge")) {
        st.radius = [] { return 9.0; };
        st.fill = [] { return Theme::instance()->accentSoft(); };
    } else if (exactly(w, "QLineEdit") && name != QLatin1String("Omnibox")
               && !qobject_cast<QComboBox*>(w->parentWidget()) && !qobject_cast<QAbstractSpinBox*>(w->parentWidget())) {
        auto* le = static_cast<QLineEdit*>(w);
        if (!le->hasFrame()) return;                  // frameless fields sit inside something that draws the box
        QPointer<QLineEdit> pl(le);
        st.radius = [name] { return qreal(name == QLatin1String("Search") ? Theme::instance()->metrics().radiusMd : 8); };
        st.fill = [pl] { auto* t = Theme::instance(); return pl && pl->hasFocus() ? t->surface() : t->fill(); };
        st.border = [pl] { return pl && pl->hasFocus() ? Theme::instance()->accent() : clear(); };
    } else if (exactly(w, "QComboBox") || exactly(w, "QSpinBox") || exactly(w, "QDoubleSpinBox")) {
        QPointer<QWidget> p(w);
        st.radius = [] { return 8.0; };
        st.fill = [p] {
            auto* t = Theme::instance();
            const bool focus = p && (p->hasFocus() || (p->focusProxy() && p->focusProxy()->hasFocus()));
            return focus ? t->surface() : t->fill();
        };
        st.border = [p] {
            const bool focus = p && (p->hasFocus() || (p->focusProxy() && p->focusProxy()->hasFocus()));
            return focus ? Theme::instance()->accent() : clear();
        };
    } else {
        return;
    }
    w->setProperty("smoothSurface", true);
    RoundedSurface::install(w, st);
    Q_UNUSED(pw);
}

// Windows 11 rounds the window of a menu, tooltip or drop-down list itself (antialiased, with its system border and
// shadow); the sheet then draws no border or radius of its own for them.
void roundTopLevel(QWidget* w) {
    if (!SmoothSurfaces::roundedWindows()) return;
    const HWND h = reinterpret_cast<HWND>(w->winId());
    const int pref = 3;                                  // DWMWCP_ROUNDSMALL
    DwmSetWindowAttribute(h, 33 /*DWMWA_WINDOW_CORNER_PREFERENCE*/, &pref, sizeof pref);
    const QColor c = Theme::instance()->hairline();
    const COLORREF border = RGB(c.red(), c.green(), c.blue());
    DwmSetWindowAttribute(h, 34 /*DWMWA_BORDER_COLOR*/, &border, sizeof border);
}
} // namespace

bool SmoothSurfaces::roundedWindows() {
    static const bool w11 = QOperatingSystemVersion::current() >= QOperatingSystemVersion::Windows11;
    return w11;
}

void SmoothSurfaces::install() {
    static SmoothSurfaces* s = nullptr;
    if (s) return;
    s = new SmoothSurfaces(qApp);
    qApp->installEventFilter(s);
}

bool SmoothSurfaces::eventFilter(QObject* o, QEvent* e) {
    // Icon-only buttons: screen readers read the tooltip as the button's name ("Downloads (Ctrl+J)" -> "Downloads").
    if ((e->type() == QEvent::ToolTipChange || e->type() == QEvent::Polish) && o->isWidgetType()) {
        if (auto* b = qobject_cast<QAbstractButton*>(o); b && b->text().isEmpty() && b->accessibleName().isEmpty() && !b->toolTip().isEmpty())
            b->setAccessibleName(b->toolTip().section(QLatin1String(" ("), 0, 0));
    }
    if (e->type() == QEvent::Polish && o->isWidgetType()) {
        auto* w = static_cast<QWidget*>(o);
        if (!w->property("smoothSurface").toBool() && themed(w)) installFor(w);
    } else if (e->type() == QEvent::Show && o->isWidgetType()) {
        auto* w = static_cast<QWidget*>(o);
        if (w->isWindow() && (qobject_cast<QMenu*>(w) || exactly(w, "QTipLabel") || exactly(w, "QComboBoxPrivateContainer")))
            roundTopLevel(w);
    }
    return false;
}

} // namespace sb
