#pragma once
#include "features/FirefoxImporter.h"
#include <QDialog>

namespace sb {

class FirefoxImportCard;

// First-run / "> import firefox" dialog: a frameless 14px-radius shell around the shared import card.
class FirefoxImportDialog : public QDialog {
    Q_OBJECT
public:
    explicit FirefoxImportDialog(const FirefoxImporter::Detection& det, QWidget* parent = nullptr);
    FirefoxImportCard* card() const { return m_card; }

protected:
    void mousePressEvent(QMouseEvent*) override;
    void paintEvent(QPaintEvent*) override;

private:
    FirefoxImportCard* m_card;
};

} // namespace sb
