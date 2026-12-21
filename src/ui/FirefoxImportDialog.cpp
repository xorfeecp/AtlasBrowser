#include "ui/FirefoxImportDialog.h"
#include "ui/FirefoxImportCard.h"
#include "ui/Theme.h"
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

namespace sb {

FirefoxImportDialog::FirefoxImportDialog(const FirefoxImporter::Detection& det, QWidget* parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setModal(true);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(24, 24, 24, 24);
    auto* shell = new QFrame(this);
    shell->setObjectName("DialogShell");
    shell->setStyleSheet(QString("QFrame#DialogShell{background:%1;border:1px solid %2;border-radius:14px;}")
                             .arg(Theme::instance()->surface().name(), Theme::instance()->hairline().name(QColor::HexArgb)));
    auto* shadow = new QGraphicsDropShadowEffect(shell);
    shadow->setBlurRadius(40);
    shadow->setOffset(0, 12);
    shadow->setColor(QColor(0, 0, 0, 60));
    shell->setGraphicsEffect(shadow);
    outer->addWidget(shell);
    auto* lay = new QVBoxLayout(shell);
    lay->setContentsMargins(14, 8, 14, 14);
    lay->setSpacing(6);
    auto* top = new QHBoxLayout;
    auto* title = new QLabel(tr("Welcome — bring your Firefox with you"), shell);
    title->setFont(Theme::instance()->uiFont(12, QFont::Medium));
    title->setStyleSheet(QString("color:%1;border:none;").arg(Theme::instance()->text2().name()));
    top->addWidget(title, 1);
    auto* close = new QToolButton(shell);
    close->setObjectName("Chrome");
    close->setIcon(Theme::instance()->glyph(Theme::Close, 14, Theme::instance()->text2()));
    close->setFixedSize(28, 28);
    connect(close, &QToolButton::clicked, this, &QDialog::reject);
    top->addWidget(close);
    lay->addLayout(top);
    m_card = new FirefoxImportCard(det, shell);
    m_card->setStyleSheet("QFrame#SettingsCard{border:none;background:transparent;}");
    lay->addWidget(m_card);
    setFixedWidth(500 + 48);
}

void FirefoxImportDialog::paintEvent(QPaintEvent*) {}

void FirefoxImportDialog::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton && e->position().y() < 70 && windowHandle()) windowHandle()->startSystemMove();
}

} // namespace sb
