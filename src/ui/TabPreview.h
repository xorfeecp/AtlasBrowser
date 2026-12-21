#pragma once
#include <QIcon>
#include <QPixmap>
#include <QPoint>
#include <QString>

namespace sb {

// The floating 220px hover card for sidebar and top-bar tabs: page thumbnail (when one was captured), full title,
// domain and the tab's state (active / asleep / playing). A top-level tool window, so it can overlap the native
// WebView2 page. One shared instance.
struct TabPreview {
    struct Data { QIcon icon; QString title, url, state; QPixmap thumb; };
    // `anchor` is the global point the card's top-left (sidebar) or top-centre (top tabs) goes to.
    static void show(const QPoint& anchor, const Data& d, bool centreOnAnchor = false);
    static void hide();
    static bool enabled();      // Settings › Hover tab previews and not in Zen mode
};

} // namespace sb
