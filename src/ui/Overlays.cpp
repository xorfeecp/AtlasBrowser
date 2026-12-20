#include "ui/Overlays.h"
#include "ui/BrowserTab.h"
#include "ui/Theme.h"
#include "core/WebView.h"
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QDateTime>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScreen>
#include <QSizeGrip>
#include <QStandardPaths>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <functional>
#include <QLinearGradient>
#include <QCursor>
#include <windows.h>

namespace sb {

// ----------------------------------------------------------------- Backdrop
Backdrop::Backdrop(QWidget* owner)
    : QWidget(owner->window(), Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_ShowWithoutActivating);
}

void Backdrop::showOver(const QRect& r) {
    setGeometry(r);
    show();
}

void Backdrop::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0, 0, 0, Theme::instance()->dark() ? 110 : 46));
}

void Backdrop::mousePressEvent(QMouseEvent*) { emit clicked(); }

// -------------------------------------------------------------- PeekWindow
PeekWindow::PeekWindow(QWidget* owner, const QString& profileId, bool inPrivate)
    : QWidget(owner->window(), Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint), m_owner(owner) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    m_backdrop = new Backdrop(owner);
    connect(m_backdrop, &Backdrop::clicked, this, &PeekWindow::dismiss);

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(12, 10, 12, 12);
    lay->setSpacing(8);
    auto* header = new QHBoxLayout;
    m_urlLabel = new QLabel(this);
    m_urlLabel->setFont(Theme::instance()->uiFont(12, QFont::Medium));
    m_urlLabel->setStyleSheet(QString("color:%1;").arg(Theme::instance()->text2().name()));
    header->addWidget(m_urlLabel, 1);
    auto* openBtn = new QPushButton(Theme::instance()->glyph(Theme::ExternalLink, 14, Theme::instance()->text2()),
                                    tr(" Expand to Full Tab"), this);
    openBtn->setObjectName("Flat");
    openBtn->setToolTip(tr("Ctrl+Enter"));
    auto* closeBtn = new QPushButton(Theme::instance()->glyph(Theme::Close, 12, Theme::instance()->text2()),
                                     tr(" Close (Esc)"), this);
    closeBtn->setObjectName("Flat");
    header->addWidget(openBtn);
    header->addWidget(closeBtn);
    lay->addLayout(header);
    connect(closeBtn, &QPushButton::clicked, this, &PeekWindow::dismiss);
    connect(openBtn, &QPushButton::clicked, this, [this] { if (auto* v = takeView()) emit promote(v); dismiss(); });

    m_body = new QWidget(this);
    auto* bl = new QVBoxLayout(m_body);
    bl->setContentsMargins(0, 0, 0, 0);
    WebView::Options o;
    o.profileId = profileId;
    o.inPrivate = inPrivate;
    m_view = new WebView(std::move(o), m_body);
    bl->addWidget(m_view);
    lay->addWidget(m_body, 1);
    m_view->setAcceleratorOverride([this](const QKeySequence& k) { return handleKey(k); });
    connect(m_view, &WebView::urlChanged, this, [this](const QUrl& u) {
        m_urlLabel->setText(QFontMetrics(m_urlLabel->font()).elidedText(u.toDisplayString(), Qt::ElideMiddle, 420));
    });
    connect(m_view, &WebView::newWindowRequested, this,
            [this](const QUrl& u, com::ComPtr<ICoreWebView2NewWindowRequestedEventArgs> args) {
                args->put_Handled(TRUE);
                m_view->navigate(u);
            });
}

bool PeekWindow::handleKey(const QKeySequence& k) {
    if (k == QKeySequence(Qt::Key_Escape)) { dismiss(); return true; }
    if (k == QKeySequence(Qt::CTRL | Qt::Key_Return)) {
        if (auto* v = takeView()) emit promote(v);
        dismiss();
        return true;
    }
    return false;
}

void PeekWindow::keyPressEvent(QKeyEvent* e) {
    if (handleKey(QKeySequence(e->keyCombination()))) return;
    QWidget::keyPressEvent(e);
}

void PeekWindow::open(const QUrl& url, const QRect& area) {
    m_backdrop->showOver(area);
    const int w = int(area.width() * 0.78), h = int(area.height() * 0.82);
    setGeometry(area.center().x() - w / 2, area.center().y() - h / 2 + 6, w, h);
    m_urlLabel->setText(url.toDisplayString());
    m_view->navigate(url);
    show();
    raise();
    activateWindow();
    QTimer::singleShot(150, m_view, &WebView::focusPage);
}

WebView* PeekWindow::takeView() {
    if (!m_view) return nullptr;
    WebView* v = m_view;
    m_view = nullptr;
    v->setAcceleratorOverride({});
    disconnect(v, nullptr, this, nullptr);
    v->setParent(nullptr);
    return v;
}

void PeekWindow::dismiss() {
    m_backdrop->hide();
    m_backdrop->deleteLater();
    emit closed();
    close();
}

void PeekWindow::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
    p.fillPath(path.translated(0, 3), QColor(0, 0, 0, 14));
    p.fillPath(path, Theme::instance()->surface());
    p.setPen(QPen(Theme::instance()->hairline(), 1));
    p.drawPath(path);
}

// ----------------------------------------------------------- RegionSelector
RegionSelector::RegionSelector(QWidget* owner)
    : QWidget(owner->window(), Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_DeleteOnClose);
    setCursor(Qt::CrossCursor);
}

void RegionSelector::start(const QRect& r) {
    setGeometry(r);
    show();
    raise();
    activateWindow();
    setFocus();
}

void RegionSelector::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const QRect sel = QRect(m_a, m_b).normalized();
    QPainterPath dim;
    dim.addRect(rect());
    if (m_dragging) dim.addRect(sel);
    p.fillPath(dim, QColor(0, 0, 0, 90));
    if (m_dragging) {
        p.setPen(QPen(Qt::white, 1, Qt::DashLine));
        p.drawRect(sel.adjusted(0, 0, -1, -1));
        p.setFont(Theme::instance()->uiFont(11));
        p.drawText(sel.bottomRight() + QPoint(-70, 16), QString("%1 × %2").arg(sel.width()).arg(sel.height()));
    } else {
        p.setPen(Qt::white);
        p.setFont(Theme::instance()->uiFont(13, QFont::Medium));
        p.drawText(rect(), Qt::AlignCenter, tr("Drag to capture a region  ·  Esc to cancel"));
    }
}

void RegionSelector::mousePressEvent(QMouseEvent* e) { m_a = m_b = e->pos(); m_dragging = true; update(); }
void RegionSelector::mouseMoveEvent(QMouseEvent* e) { if (m_dragging) { m_b = e->pos(); update(); } }
void RegionSelector::mouseReleaseEvent(QMouseEvent*) {
    const QRect sel = QRect(m_a, m_b).normalized();
    close();
    if (sel.width() > 4 && sel.height() > 4) emit selected(sel); else emit cancelled();
}
void RegionSelector::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { close(); emit cancelled(); }
}

// ------------------------------------------------------------ CaptureResult
CaptureResult::CaptureResult(const QImage& img, const QString& name, QWidget* owner)
    : QWidget(owner->window(), Qt::Tool) {
    setAttribute(Qt::WA_DeleteOnClose);
    setObjectName("Dialog");
    setWindowTitle(tr("Capture"));
    auto* lay = new QVBoxLayout(this);
    auto* preview = new QLabel(this);
    preview->setAlignment(Qt::AlignCenter);
    preview->setPixmap(QPixmap::fromImage(img.scaled(520, 380, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    lay->addWidget(preview, 1);
    auto* info = new QLabel(tr("%1 × %2 px — copied to clipboard").arg(img.width()).arg(img.height()), this);
    info->setStyleSheet(QString("color:%1;").arg(Theme::instance()->muted().name()));
    lay->addWidget(info);
    auto* row = new QHBoxLayout;
    row->addStretch();
    auto* save = new QPushButton(tr("Save PNG…"), this);
    save->setDefault(true);
    auto* done = new QPushButton(tr("Done"), this);
    row->addWidget(done);
    row->addWidget(save);
    lay->addLayout(row);
    QApplication::clipboard()->setImage(img);
    connect(done, &QPushButton::clicked, this, &QWidget::close);
    connect(save, &QPushButton::clicked, this, [this, img, name] {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const QString path = QFileDialog::getSaveFileName(this, tr("Save Capture"), dir + "/" + name, "PNG (*.png)");
        if (!path.isEmpty()) img.save(path, "PNG");
        close();
    });
    resize(560, 470);
}

// ---------------------------------------------------------------- PipWindow
static const char* kPipOn = R"JS((function(){
  var vs = Array.prototype.slice.call(document.querySelectorAll('video'));
  vs.sort(function(a,b){ return b.clientWidth*b.clientHeight - a.clientWidth*a.clientHeight; });
  var v = vs[0]; if (!v) return false;
  window.__sbPip = { v: v, style: v.getAttribute('style') || '', html: document.documentElement.style.overflow };
  v.style.cssText += ';position:fixed!important;inset:0!important;width:100vw!important;height:100vh!important;' +
    'max-width:none!important;max-height:none!important;z-index:2147483647!important;background:#000!important;object-fit:contain!important;';
  document.documentElement.style.overflow = 'hidden';
  return true; })())JS";
static const char* kPipOff = R"JS((function(){
  var s = window.__sbPip; if (!s) return;
  s.v.setAttribute('style', s.style); document.documentElement.style.overflow = s.html; window.__sbPip = null; })())JS";

// Hover controls for the PiP window. A separate top-level window, because the page's native child
// HWND would hide any ordinary child widget. Masked to the top bar + the resize corner so the video
// stays clickable everywhere else.
class PipControls : public QWidget {
public:
    PipControls(PipWindow* pip, std::function<void()> togglePlay, std::function<void()> toggleMute,
                std::function<void()> backToTab)
        : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint),
          m_pip(pip) {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_ShowWithoutActivating);
        m_bar = new QWidget(this);
        auto* l = new QHBoxLayout(m_bar);
        l->setContentsMargins(10, 0, 10, 0);
        l->setSpacing(4);
        auto mk = [this, l](Theme::Glyph g, const QString& tip, std::function<void()> fn) {
            auto* b = new QToolButton(this);
            b->setIcon(Theme::instance()->glyph(g, 16, QColor(Qt::white)));
            b->setIconSize({16, 16});
            b->setFixedSize(30, 30);
            b->setToolTip(tip);
            b->setStyleSheet("QToolButton{background:transparent;border:none;border-radius:15px;}"
                             "QToolButton:hover{background:rgba(255,255,255,0.22);}");
            connect(b, &QToolButton::clicked, this, std::move(fn));
            l->addWidget(b);
            return b;
        };
        m_play = mk(Theme::Pause, tr("Play / Pause"), [this, togglePlay] {
            togglePlay();
            m_playing = !m_playing;
            m_play->setIcon(Theme::instance()->glyph(m_playing ? Theme::Pause : Theme::Play, 16, Qt::white));
        });
        mk(Theme::Volume, tr("Mute"), [this, toggleMute] {
            toggleMute();
            m_muted = !m_muted;
            m_mute->setIcon(Theme::instance()->glyph(m_muted ? Theme::Mute : Theme::Volume, 16, Qt::white));
        });
        m_mute = qobject_cast<QToolButton*>(l->itemAt(1)->widget());
        l->addStretch(1);
        auto* back = new QPushButton(Theme::instance()->glyph(Theme::ExternalLink, 14, Qt::white), tr(" Back to Tab"), this);
        back->setStyleSheet("QPushButton{background:rgba(255,255,255,0.18);color:white;border:none;border-radius:13px;"
                            "padding:5px 12px;font-weight:600;}QPushButton:hover{background:rgba(255,255,255,0.3);}");
        connect(back, &QPushButton::clicked, this, [backToTab = std::move(backToTab)] { backToTab(); });
        l->addWidget(back);
    }

    void follow() {
        const QRect g = m_pip->geometry();
        setGeometry(g);
        l_updateMask();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QLinearGradient grad(0, 0, 0, kBar);
        grad.setColorAt(0, QColor(0, 0, 0, 150));
        grad.setColorAt(1, QColor(0, 0, 0, 0));
        p.fillRect(QRect(0, 0, width(), kBar), grad);
        // resize corner (three dots)
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 190));
        for (int i = 0; i < 3; ++i) p.drawEllipse(QPointF(width() - 9 - i * 5, height() - 9), 1.3, 1.3);
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) return;
        if (inGrip(e->position().toPoint())) {
            m_resizing = true;
            m_press = e->globalPosition().toPoint();
            m_startSize = m_pip->size();
        } else {
            ReleaseCapture();
            SendMessageW(reinterpret_cast<HWND>(m_pip->winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (m_resizing) {
            const QPoint d = e->globalPosition().toPoint() - m_press;
            const int w = std::max(240, m_startSize.width() + d.x());
            const int h = std::max(140, m_startSize.height() + d.y());
            m_pip->resize(w, h);
            follow();
        }
        setCursor(inGrip(e->position().toPoint()) ? Qt::SizeFDiagCursor : Qt::ArrowCursor);
    }
    void mouseReleaseEvent(QMouseEvent*) override { m_resizing = false; }

public:
    static constexpr int kBar = 44;
    void applyLayoutGeometry() {
        m_bar->setGeometry(0, 0, width(), kBar);
    }
    void resizeEvent(QResizeEvent* e) override {
        QWidget::resizeEvent(e);
        applyLayoutGeometry();
        l_updateMask();
    }

private:
    bool inGrip(const QPoint& p) const { return p.x() > width() - 26 && p.y() > height() - 26; }
    void l_updateMask() {
        QRegion r(0, 0, width(), kBar);
        r += QRegion(width() - 26, height() - 26, 26, 26);
        setMask(r);
    }
    PipWindow* m_pip;
    QWidget* m_bar = nullptr;
    QToolButton* m_play = nullptr;
    QToolButton* m_mute = nullptr;
    bool m_playing = true, m_muted = false, m_resizing = false;
    QPoint m_press;
    QSize m_startSize;
};

PipWindow::PipWindow(BrowserTab* tab)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), m_tab(tab) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tab->title());
    setMinimumSize(240, 140);
    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(1, 1, 1, 1);   // 1px hairline ring around the video
    m_view = tab->takeView();
    if (m_view) {
        lay->addWidget(m_view);
        m_view->show();
        m_view->setPageVisible(true);
        m_view->setCornerRadius(11);
        m_view->executeScript(kPipOn);
    }
    setStyleSheet("background:#D5D6DB;");
    const QRect avail = QApplication::primaryScreen()->availableGeometry();
    setGeometry(avail.right() - 500, avail.bottom() - 300, 480, 284);

    QPointer<WebView> v = m_view;
    m_controls = new PipControls(
        this,
        [v] { if (v) v->executeScript("(function(){var v=[].slice.call(document.querySelectorAll('video')).sort(function(a,b){return b.videoWidth*b.videoHeight-a.videoWidth*a.videoHeight})[0];if(v){v.paused?v.play():v.pause();}})()"); },
        [v] { if (v) v->setMuted(!v->isMuted()); },
        [this] { close(); });
    m_hover.setInterval(120);
    connect(&m_hover, &QTimer::timeout, this, [this] {
        auto* c = static_cast<PipControls*>(m_controls);
        const bool inside = geometry().contains(QCursor::pos());
        if (inside && !c->isVisible()) { c->follow(); c->show(); c->raise(); }
        else if (!inside && c->isVisible() && !c->underMouse()) c->hide();
        else if (inside) c->follow();
    });
    m_hover.start();
}

PipWindow::~PipWindow() {
    m_hover.stop();
    delete m_controls;
    restore();
}

void PipWindow::restore() {
    if (!m_view) return;
    m_view->executeScript(kPipOff);
    m_view->setCornerRadius(9);
    if (m_tab) m_tab->restoreView(m_view);
    else m_view->deleteLater();
    m_view = nullptr;
    emit closed();
}

void PipWindow::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    const qreal dpr = devicePixelRatioF();
    if (HRGN rgn = CreateRoundRectRgn(0, 0, int(width() * dpr) + 1, int(height() * dpr) + 1, int(24 * dpr), int(24 * dpr)))
        SetWindowRgn(reinterpret_cast<HWND>(winId()), rgn, TRUE);
}

void PipWindow::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) {
        ReleaseCapture();
        SendMessageW(reinterpret_cast<HWND>(winId()), WM_NCLBUTTONDOWN, HTCAPTION, 0);
    }
}

void PipWindow::mouseMoveEvent(QMouseEvent* e) { QWidget::mouseMoveEvent(e); }

void PipWindow::closeEvent(QCloseEvent* e) {
    if (m_controls) m_controls->hide();
    restore();
    QWidget::closeEvent(e);
}

} // namespace sb
