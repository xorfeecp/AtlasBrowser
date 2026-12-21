#include "ui/Modal.h"
#include "ui/Theme.h"
#include <QApplication>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace sb {

// ------------------------------------------------------------------- Scrim
Scrim::Scrim() : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents, false);
    setFocusPolicy(Qt::NoFocus);
}

Scrim* Scrim::instance() {
    static Scrim* s = new Scrim;
    return s;
}

void Scrim::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(15, 23, 42, 61));   // rgba(15, 23, 42, 0.24)
}

void Scrim::syncGeometry() {
    if (m_owner) setGeometry(m_owner->window()->geometry());
}

bool Scrim::eventFilter(QObject* o, QEvent* e) {
    if (m_owner && o == m_owner->window() &&
        (e->type() == QEvent::Move || e->type() == QEvent::Resize || e->type() == QEvent::WindowStateChange))
        syncGeometry();
    return false;
}

void Scrim::acquire(QWidget* owner, QObject* who) {
    if (!owner || !who) return;
    Scrim* s = instance();
    if (s->m_holders.contains(who)) return;
    if (s->m_holders.isEmpty()) {
        s->m_owner = owner->window();
        s->m_owner->installEventFilter(s);
        s->syncGeometry();
        s->show();
    }
    s->m_holders.insert(who);
    // The modal itself must stay above the scrim.
    if (auto* w = qobject_cast<QWidget*>(who)) w->raise();
}

void Scrim::release(QObject* who) {
    Scrim* s = instance();
    if (!s->m_holders.remove(who)) return;
    if (s->m_holders.isEmpty()) {
        if (s->m_owner) s->m_owner->window()->removeEventFilter(s);
        s->hide();
    }
}

namespace {
class DialogTracker : public QObject {
public:
    bool eventFilter(QObject* o, QEvent* e) override {
        auto* d = qobject_cast<QDialog*>(o);
        if (!d || !d->parentWidget()) return false;
        if (e->type() == QEvent::Show) Scrim::acquire(d->parentWidget(), d);
        else if (e->type() == QEvent::Hide || e->type() == QEvent::Close) Scrim::release(d);
        return false;
    }
};
} // namespace

void Scrim::autoTrackDialogs() {
    static DialogTracker* t = nullptr;
    if (t) return;
    t = new DialogTracker;
    qApp->installEventFilter(t);
}

// ------------------------------------------------------- CustomModalDialog
CustomModalDialog::CustomModalDialog(QWidget* parent, const QString& title, const QString& subtitle)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    auto* th = Theme::instance();
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(28, 24, 28, 36);   // room for the shadow
    m_card = new QWidget(this);
    m_card->setObjectName("ModalCard");
    m_card->setAttribute(Qt::WA_StyledBackground);
    m_card->setStyleSheet(QString("#ModalCard{background:%1;border:1px solid %2;border-radius:14px;}")
                              .arg(th->surface().name(), th->hairline().name(QColor::HexArgb)));
    auto* shadow = new QGraphicsDropShadowEffect(m_card);
    shadow->setBlurRadius(36);
    shadow->setOffset(0, 10);
    shadow->setColor(QColor(15, 23, 42, 64));
    m_card->setGraphicsEffect(shadow);
    outer->addWidget(m_card);

    m_body = new QVBoxLayout(m_card);
    m_body->setContentsMargins(20, 18, 20, 16);
    m_body->setSpacing(10);
    auto* t = new QLabel(title, m_card);
    t->setFont(th->headerFont(15, QFont::DemiBold));
    t->setStyleSheet(QString("color:%1;").arg(th->text().name()));
    m_body->addWidget(t);
    if (!subtitle.isEmpty()) {
        auto* s = new QLabel(subtitle, m_card);
        s->setWordWrap(true);
        s->setFont(th->uiFont(12));
        s->setStyleSheet(QString("color:%1;").arg(th->muted().name()));
        m_body->addWidget(s);
    }
    setCardWidth(m_cardWidth);
}

void CustomModalDialog::setCardWidth(int w) {
    m_cardWidth = w;
    setFixedWidth(w + 56);
}

void CustomModalDialog::setButtons(const QString& okText, bool danger, bool showCancel) {
    auto* th = Theme::instance();
    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 8, 0, 0);
    row->setSpacing(8);
    row->addStretch(1);
    if (showCancel) {
        auto* cancel = new QPushButton(tr("Cancel"), m_card);
        cancel->setFixedHeight(32);
        cancel->setCursor(Qt::PointingHandCursor);
        cancel->setFont(th->uiFont(13, QFont::Medium));
        cancel->setStyleSheet(QString("QPushButton{background:%1;color:%2;border:none;border-radius:8px;padding:0 16px;}"
                                      "QPushButton:hover{background:%3;}")
                                  .arg(th->fill().name(), th->text().name(), th->fillHover().name()));
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        row->addWidget(cancel);
    }
    auto* ok = new QPushButton(okText, m_card);
    ok->setFixedHeight(32);
    ok->setDefault(true);
    ok->setCursor(Qt::PointingHandCursor);
    ok->setFont(th->uiFont(13, QFont::DemiBold));
    const QString bg = danger ? QStringLiteral("#E5484D") : th->accent().name();
    ok->setStyleSheet(QString("QPushButton{background:%1;color:white;border:none;border-radius:8px;padding:0 18px;}"
                              "QPushButton:hover{background:%2;}").arg(bg, QColor(bg).darker(110).name()));
    connect(ok, &QPushButton::clicked, this, &QDialog::accept);
    row->addWidget(ok);
    m_body->addLayout(row);
}

void CustomModalDialog::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    if (auto* p = parentWidget()) {
        const QRect g = p->window()->geometry();
        move(g.center() - QPoint(width() / 2, height() / 2));
    }
}

void CustomModalDialog::paintEvent(QPaintEvent*) {}   // fully translucent; the card draws itself

void CustomModalDialog::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) m_dragFrom = e->globalPosition().toPoint() - frameGeometry().topLeft();
}
void CustomModalDialog::mouseMoveEvent(QMouseEvent* e) {
    if (e->buttons() & Qt::LeftButton) move(e->globalPosition().toPoint() - m_dragFrom);
}

static QLineEdit* modalEdit(QWidget* parent, const QString& value, const QString& placeholder) {
    auto* th = Theme::instance();
    auto* le = new QLineEdit(value, parent);
    le->setPlaceholderText(placeholder);
    le->setFixedHeight(34);
    le->setFont(th->uiFont(13));
    le->setStyleSheet(QString("QLineEdit{background:%1;color:%2;border:1px solid %3;border-radius:8px;padding:0 10px;"
                              "selection-background-color:%4;selection-color:white;}"
                              "QLineEdit:focus{background:%5;border:1px solid %4;}")
                          .arg(th->fill().name(), th->text().name(), th->hairline().name(QColor::HexArgb),
                               th->accent().name(), th->surface().name()));
    return le;
}

bool CustomModalDialog::getFields(QWidget* parent, const QString& title, const QString& subtitle, const QList<Field>& fields,
                                  QStringList* values, const QString& okText) {
    CustomModalDialog d(parent, title, subtitle);
    auto* th = Theme::instance();
    QList<QLineEdit*> edits;
    for (const auto& f : fields) {
        auto* lab = new QLabel(f.label, d.m_card);
        lab->setFont(th->uiFont(12, QFont::Medium));
        lab->setStyleSheet(QString("color:%1;").arg(th->text2().name()));
        d.m_body->addWidget(lab);
        edits << modalEdit(d.m_card, f.value, f.placeholder);
        d.m_body->addWidget(edits.last());
    }
    d.setButtons(okText.isEmpty() ? tr("Save") : okText);
    if (!edits.isEmpty()) { edits.first()->setFocus(); edits.first()->selectAll(); }
    if (d.exec() != QDialog::Accepted) return false;
    if (values) { values->clear(); for (auto* e : edits) values->push_back(e->text().trimmed()); }
    return true;
}

QString CustomModalDialog::getText(QWidget* parent, const QString& title, const QString& label, const QString& def,
                                   bool* ok, const QString& okText) {
    QStringList v;
    const bool accepted = getFields(parent, title, {}, {{label, def, {}}}, &v, okText);
    if (ok) *ok = accepted;
    return accepted && !v.isEmpty() ? v.first() : QString();
}

bool CustomModalDialog::question(QWidget* parent, const QString& title, const QString& text, const QString& okText, bool danger) {
    CustomModalDialog d(parent, title, text);
    d.setButtons(okText.isEmpty() ? tr("OK") : okText, danger);
    return d.exec() == QDialog::Accepted;
}

void CustomModalDialog::info(QWidget* parent, const QString& title, const QString& text) {
    CustomModalDialog d(parent, title, text);
    d.setButtons(tr("OK"), false, false);
    d.exec();
}

} // namespace sb
