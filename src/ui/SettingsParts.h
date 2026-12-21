#pragma once
// Building blocks shared by the Settings pages (Dialogs.cpp and ui/redesign/SettingsRedesign.cpp).
#include "ui/Theme.h"
#include <QBoxLayout>
#include <QFrame>
#include <QLabel>
#include <functional>

namespace sb::settingsui {

// A titled card: rows are added with row(); every row is "title + subtitle ........ control".
class CardBox : public QFrame {
public:
    explicit CardBox(QWidget* parent = nullptr) : QFrame(parent) {
        setObjectName("SettingsCard");
        m_lay = new QVBoxLayout(this);
        m_lay->setContentsMargins(16, 6, 16, 6);
        m_lay->setSpacing(0);
    }
    QVBoxLayout* lay() const { return m_lay; }
    void row(const QString& title, const QString& sub, QWidget* control, bool stack = false) {
        auto* th = Theme::instance();
        if (m_count++) {
            auto* line = new QFrame(this);
            line->setFixedHeight(1);
            line->setStyleSheet(QString("background:%1;border:none;").arg(th->hairline().name(QColor::HexArgb)));
            m_lay->addWidget(line);
        }
        auto* w = new QWidget(this);
        auto* box = new QBoxLayout(stack ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight, w);
        box->setContentsMargins(0, 12, 0, 12);
        box->setSpacing(stack ? 8 : 16);
        auto* col = new QVBoxLayout;
        col->setSpacing(2);
        auto* t = new QLabel(title, w);
        t->setFont(th->uiFont(13, QFont::Medium));
        col->addWidget(t);
        if (!sub.isEmpty()) {
            auto* s = new QLabel(sub, w);
            s->setWordWrap(true);
            s->setFont(th->uiFont(12));
            s->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
            col->addWidget(s);
        }
        box->addLayout(col, stack ? 0 : 1);
        if (control) box->addWidget(control, 0, stack ? Qt::Alignment() : Qt::AlignVCenter);
        m_lay->addWidget(w);
    }
private:
    QVBoxLayout* m_lay;
    int m_count = 0;
};

inline QLabel* pageTitle(const QString& text, QWidget* parent) {
    auto* l = new QLabel(text, parent);
    l->setFont(Theme::instance()->headerFont(20, QFont::DemiBold));
    return l;
}

inline QWidget* pageShell(const QString& title, const std::function<void(QVBoxLayout*)>& fill) {
    auto* page = new QWidget;
    auto* v = new QVBoxLayout(page);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(14);
    v->addWidget(pageTitle(title, page));
    fill(v);
    v->addStretch(1);
    return page;
}


} // namespace sb::settingsui
