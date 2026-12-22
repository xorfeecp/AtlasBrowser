#include "ui/design/FitAudit.h"
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QWidget>

namespace sb::FitAudit {

QStringList cutText(QWidget* root, int max) {
    QStringList bad;
    if (!root || !root->isVisible()) return bad;
    for (QWidget* w : root->findChildren<QWidget*>()) {
        if (bad.size() >= max) break;
        if (!w->isVisibleTo(root) || w->width() <= 0) continue;
        if (auto* e = qobject_cast<QLineEdit*>(w); e && e->text().isEmpty() && !e->placeholderText().isEmpty()) {
            // A hint the field would elide ("Search or e…"): Qt shortens placeholders silently.
            const QMargins tm = e->textMargins();
            int avail = e->width() - tm.left() - tm.right() - 6;
            for (QToolButton* b : e->findChildren<QToolButton*>(Qt::FindDirectChildrenOnly)) if (b->isVisibleTo(e)) avail -= b->width();
            const int need = e->fontMetrics().horizontalAdvance(e->placeholderText());
            if (need > avail)
                bad << QStringLiteral("hint '%1' needs %2 px, has %3").arg(e->placeholderText().left(32)).arg(need).arg(avail);
            continue;
        }
        auto* l = qobject_cast<QLabel*>(w);
        auto* b = qobject_cast<QAbstractButton*>(w);
        const QString text = l ? l->text() : b ? b->text() : QString();
        if (text.trimmed().isEmpty() || text.contains(QChar(0x2026)) || (l && !l->pixmap().isNull())) continue;
        const QString name = QString(text).remove('&').simplified().left(32);
        if (b && b->width() + 1 < b->sizeHint().width())
            bad << QStringLiteral("'%1' needs %2 px, has %3").arg(name).arg(b->sizeHint().width()).arg(b->width());
        else if (l && !l->wordWrap() && l->textFormat() != Qt::RichText && !Qt::mightBeRichText(text)
                 && l->width() + 1 < l->sizeHint().width())
            bad << QStringLiteral("'%1' needs %2 px, has %3").arg(name).arg(l->sizeHint().width()).arg(l->width());
        else if (l && l->wordWrap() && l->heightForWidth(l->width()) > l->height() + 1)
            bad << QStringLiteral("'%1' needs %2 px tall, has %3").arg(name).arg(l->heightForWidth(l->width())).arg(l->height());
        else {
            // Reaching past a parent's side (the settings page slid under its sidebar, a card wider than its row).
            const QRect r(w->mapTo(root, QPoint(0, 0)), w->size());
            bool sidesOnly = false;   // once inside a scroll area's viewport, rows above and below may be scrolled away
            for (QWidget* p = w->parentWidget(); p && p != root->parentWidget(); p = p->parentWidget()) {
                const QRect pr(p->mapTo(root, QPoint(0, 0)), p->size());
                sidesOnly = sidesOnly || qobject_cast<QAbstractScrollArea*>(p->parentWidget()) != nullptr;
                if (r.left() < pr.left() - 1 || r.right() > pr.right() + 1
                    || (!sidesOnly && (r.top() < pr.top() - 1 || r.bottom() > pr.bottom() + 1))) {
                    bad << QStringLiteral("'%1' reaches past %2").arg(name, p->objectName().isEmpty() ? p->metaObject()->className() : p->objectName());
                    break;
                }
            }
        }
    }
    return bad;
}

} // namespace sb::FitAudit
