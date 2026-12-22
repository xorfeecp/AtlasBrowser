#pragma once
#include <QPixmap>
#include <QUrl>
#include <QWidget>
#include <QTimer>

class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QVBoxLayout;
class QWidget;

namespace sb {

// "Search the Web" start page shown for empty tabs and when the last tab is closed. Pure Qt (no WebView), so it
// opens instantly and reflows with the window: the column is min(640, width - 48) wide and the quick links re-grid.
class StartPage : public QWidget {
    Q_OBJECT
public:
    explicit StartPage(QWidget* parent = nullptr);
    void refresh();            // re-read favourites / theme
    void focusSearch();
    // "Show bookmarks on the New Tab page" (off by default).
    static bool showsBookmarks();
    static void setShowsBookmarks(bool on);

signals:
    void navigate(const QUrl& url);
    void action(const QString& id);     // "switcher" | "settings" | "import" | "split"

protected:
    void resizeEvent(QResizeEvent*) override;
    void fitToSize();
    QString clockText() const;
    void paintEvent(QPaintEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    void submit();
    void rebuildLinks();
    void rebuildBookmarks();
    void applyWidth();

    QWidget* m_col = nullptr;
    QLabel* m_title = nullptr;
    class BrandHero* m_hero = nullptr;
    QFrame* m_field = nullptr;
    QLineEdit* m_edit = nullptr;
    QPushButton* m_google = nullptr;
    QPushButton* m_youtube = nullptr;
    QWidget* m_chips = nullptr;
    QWidget* m_links = nullptr;
    QGridLayout* m_linkGrid = nullptr;
    QWidget* m_bmRow = nullptr;
    QTimer m_relink;                 // re-grid after a resize (never inside one)
    QGridLayout* m_bmGrid = nullptr;
    bool m_useYoutube = false;
    int m_linkCols = 0;
    int m_linkRows = 2;
    bool m_wideTitle = true;
    bool m_fitOnce = false;
    QWidget* m_sites = nullptr;          // @yt @gh @wiki @g shortcut chips
    QPushButton* m_wallBtn = nullptr;
    QLabel* m_footer = nullptr;
    QPixmap m_wallPix;                   // custom image wallpaper (cached)
    QString m_wallKey;
    void chooseWall();
    // Balanced / Premium dashboard (Minimal keeps the original page)
    void buildDashboard();
    void fillDashboard();
    QWidget* dashCard(const QString& title, int glyph);
    QLabel* m_clock = nullptr;
    QWidget* m_dash = nullptr;
    QGridLayout* m_dashGrid = nullptr;
    class QTimer* m_clockTimer = nullptr;
    QString greeting() const;
public:
    static void setWallpaper(const QString& key);   // "" | dawn | mist | sand | sage | file:<path>
    static QString wallpaper();
};

} // namespace sb
