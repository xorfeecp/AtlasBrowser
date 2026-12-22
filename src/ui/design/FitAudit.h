#pragma once
#include <QStringList>

class QWidget;

namespace sb {

// The check behind "text always fits": walks the visible labels and buttons under a window and reports every one
// whose text is cut, measured with the font actually in use. A button or one-line label narrower than its own
// size hint, a wrapped label shorter than its text needs, or any of them reaching past the side of a parent (a
// scroll area may hide rows above and below, never a side) counts. Labels that elide on purpose ("…") are skipped.
namespace FitAudit {
QStringList cutText(QWidget* root, int max = 12);
}

} // namespace sb
