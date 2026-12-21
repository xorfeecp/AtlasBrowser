#pragma once
// Pure layout maths for the Pinned Favorites grid (no Qt, so it can be unit-tested on any machine).
//
//  n  | grid        | tile            | content
//  ---+-------------+-----------------+------------------------------
//  1  | 1 x 1       | 100% x 40       | favicon + title (pill)
//  2  | 1 x 2       | 50% / 50% x 42  | favicon + title
//  3  | 1 x 3       | 33.3% each x 42 | centred favicon (tooltip = title)
//  4  | 2 x 2       | 50% / 50% x 54  | favicon over title
//  5-6| 2 x 3       | 33.3% each x 54 | favicon over title
//  7-9| 3 x 3       | 33.3% each x 54 | favicon over title
//  >9 | ceil(n/3)x3 | 33.3% each x 54 | favicon over title
//
// Widths are distributed so that  sum(colWidth) + gap*(cols-1) == availableWidth  exactly (no sub-pixel drift):
// every column gets floor(free/cols) pixels and the first (free mod cols) columns get one extra pixel.
namespace sb {

enum class FavStyle { Row, IconOnly, IconLabel };

struct FavGeom {
    int count = 0, cols = 0, rows = 0, tileH = 0, gap = 8;
    FavStyle style = FavStyle::Row;
    int totalHeight() const { return rows ? rows * tileH + (rows - 1) * gap : 0; }
};

inline FavGeom favGeometry(int n, int gap = 8) {
    FavGeom g;
    g.count = n; g.gap = gap;
    if (n <= 0) return g;
    if (n == 1)      { g.cols = 1; g.tileH = 40; g.style = FavStyle::Row; }
    else if (n == 2) { g.cols = 2; g.tileH = 42; g.style = FavStyle::Row; }
    else if (n == 3) { g.cols = 3; g.tileH = 42; g.style = FavStyle::IconOnly; }
    else if (n == 4) { g.cols = 2; g.tileH = 54; g.style = FavStyle::IconLabel; }
    else             { g.cols = 3; g.tileH = 54; g.style = FavStyle::IconLabel; }
    g.rows = (n + g.cols - 1) / g.cols;
    return g;
}

// Icons-only rail (54px sidebar): one column of 38px icon tiles.
inline FavGeom favGeometryRail(int n, int gap = 6) {
    FavGeom g;
    g.count = n; g.gap = gap;
    if (n <= 0) return g;
    g.cols = 1; g.rows = n; g.tileH = 38; g.style = FavStyle::IconOnly;
    return g;
}

inline int favColWidth(const FavGeom& g, int availableWidth, int col) {
    const int free = availableWidth - g.gap * (g.cols - 1);
    const int base = free / g.cols, extra = free % g.cols;
    return base + (col < extra ? 1 : 0);
}

inline int favColX(const FavGeom& g, int availableWidth, int col) {
    int x = 0;
    for (int c = 0; c < col; ++c) x += favColWidth(g, availableWidth, c) + g.gap;
    return x;
}

// Sidebar width: 248px expanded. `custom` > 0 (the user dragged the handle) wins, clamped to [200, 380].
// Very narrow windows (< 900px) shrink it towards 200px so the page card keeps at least ~640px.
inline int sidebarWidthFor(int windowWidth, int custom = 0) {
    if (custom > 0) return custom < 200 ? 200 : (custom > 380 ? 380 : custom);
    const int w = windowWidth >= 900 ? 248 : 248 - (900 - windowWidth) / 3;
    return w < 200 ? 200 : w;
}

} // namespace sb
