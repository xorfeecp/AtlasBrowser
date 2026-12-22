#pragma once
#include <QObject>

namespace sb {

// Antialiased rounded surfaces for the whole app.
//
// Root cause of rough corners: Qt's style-sheet engine fills a rounded background by clipping to the rounded path
// without antialiasing, so every QSS "border-radius" background (buttons, cards, fields, chips) has stair-stepped
// corners, and at 125% / 150% scaling the steps no longer line up with the (antialiased) border. Top-level menus and
// tooltips are worse: the window itself stays square, so a QSS radius leaves square corners behind the rounded fill.
//
// Fix, in one place: the theme's style sheet keeps only layout (padding, sizes, text colour) for these widgets and
// makes their background transparent; this filter paints the background and border underneath with an antialiased
// QPainterPath, from the theme's tokens, for every state (hover, pressed, checked, focus, disabled). Menus, tooltips
// and drop-down lists get Windows 11's own rounded window corners and border (crisp at every scale); Windows 10 keeps
// square ones, which never look rough. Widgets with their own local style sheet, and custom-painted subclasses, are
// left alone.
class SmoothSurfaces : public QObject {
public:
    static void install();                          // once, after QApplication exists
    static bool roundedWindows();                   // true on Windows 11 (DWM rounds top-level popups)
    bool eventFilter(QObject* o, QEvent* e) override;
private:
    using QObject::QObject;
};

} // namespace sb
