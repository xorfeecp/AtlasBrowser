#pragma once
#include <QDialog>
#include <functional>

class QLabel;

namespace sb {

// Premium: live resource diagnostics. Atlas's own interface memory is shown apart from the WebView2 engine (pages,
// GPU, extensions), with CPU and interface responsiveness over the last 15 minutes, the thresholds Atlas uses on
// this PC, and an export of everything as JSON for a bug report. Read-only apart from "Free memory now".
class DiagnosticsPanel : public QDialog {
    Q_OBJECT
public:
    explicit DiagnosticsPanel(QWidget* parent);
    std::function<void()> freeMemory;            // MainWindow: sleep background tabs, trim caches
protected:
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
private:
    void refresh();
    void exportJson();
    QWidget* m_charts = nullptr;
    QLabel* m_summary = nullptr;
    QLabel* m_limits = nullptr;
    QPoint m_drag;
};

} // namespace sb
