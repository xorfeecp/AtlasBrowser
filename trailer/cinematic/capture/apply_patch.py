"""Prepares a throw-away source tree for the trailer capture build: adds TrailerCapture.cpp and a hook, and makes icon
rasters sharp enough for 5x captures. Never committed to src/."""
import re, pathlib, shutil, sys
root = pathlib.Path(sys.argv[1]); src = root / "src"
shutil.copy(pathlib.Path(__file__).with_name("TrailerCapture.cpp"), src / "ui" / "TrailerCapture.cpp")
def sub(path, pat, rep, count=0, must=True):
    p = src / path; s = p.read_text(encoding="utf-8"); t, n = re.subn(pat, rep, s, count=count, flags=re.S)
    if must and not n: sys.exit(f"pattern not found in {path}: {pat}")
    p.write_text(t, encoding="utf-8"); print(path, n)
sub("ui/MainWindow.h", r"void runSmokeTest\(const QString& reportPath\);", r"void runSmokeTest(const QString& reportPath);\n    void trailerCapture(const QString& outDir);", 1)
sub("ui/MainWindowRedesign.cpp", r"(void MainWindow::runSmokeTest\(const QString& reportPath\) \{)", r'\1\n    if (qEnvironmentVariableIsSet("ATLAS_CAPTURE")) { trailerCapture(qEnvironmentVariable("ATLAS_CAPTURE")); return; }', 1)
# sharp icon rasters
sub("ui/SvgIconFactory.cpp", r"const qreal dpr = 2\.0;", "const qreal dpr = 6.0;")
for f in ("ui/Theme.cpp", "ui/design/Components.cpp"):
    sub(f, r"QPixmap pm\(px \* 2, px \* 2\);(\s*)pm\.setDevicePixelRatio\(2\);", r"QPixmap pm(px * 6, px * 6);\1pm.setDevicePixelRatio(6);", must=False)
for p in src.rglob("*.cpp"):
    s = p.read_text(encoding="utf-8")
    t = re.sub(r"\.pixmap\((\d+), (\d+)\)(?!\.save)", r".pixmap(QSize(\1, \2), 6.0)", s)
    if t != s: p.write_text(t, encoding="utf-8")
sub("ui/redesign/MediaController.cpp", r"devicePixelRatioF\(\)", "6.0", must=False)
# demo pages over https://<name>.example, served from a folder by WebView2 itself
sub("core/WebView.cpp", r"(    wireEvents\(\);\n    registerDocumentScripts\(\);)",
    r'''    if (qEnvironmentVariableIsSet("ATLAS_CAPTURE_PAGES"))
        if (auto w3 = m_core.as<ICoreWebView2_3>())
            for (const char* h : {"fieldnotes", "orbit", "axiom", "stillwave", "specimen", "almanac"})
                w3->SetVirtualHostNameToFolderMapping(w(QString::fromLatin1(h) + ".example").c_str(),
                    w(QDir::toNativeSeparators(qEnvironmentVariable("ATLAS_CAPTURE_PAGES"))).c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
\1''', 1)
s = (src / "core/WebView.cpp").read_text(encoding="utf-8")
if "#include <QDir>" not in s: (src / "core/WebView.cpp").write_text("#include <QDir>\n" + s, encoding="utf-8")

# painted icons: always hand QPainter a 6x raster (Qt only knows the 1x widget when it renders off screen)
helper = """#pragma once
#include <QIcon>
#include <QPainter>
#include <algorithm>
inline void capPaintIcon(const QIcon& ic, QPainter* p, const QRect& r, Qt::Alignment = Qt::AlignCenter, QIcon::Mode m = QIcon::Normal, QIcon::State s = QIcon::Off) {
    const QPixmap pm = ic.pixmap(r.size(), 6.0, m, s);
    if (pm.isNull()) return;
    p->save();
    p->setRenderHint(QPainter::SmoothPixmapTransform);
    QSizeF d = pm.deviceIndependentSize();
    d.scale(QSizeF(r.size()), Qt::KeepAspectRatio);
    p->drawPixmap(QRectF(r.center().x() + 0.5 - d.width() / 2, r.center().y() + 0.5 - d.height() / 2, d.width(), d.height()), pm, QRectF(pm.rect()));
    p->restore();
}
"""
(src / "ui" / "CapIcon.h").write_text(helper, encoding="utf-8")
def balanced(s, i):                                                  # start of the expression that ends at s[i]
    d = 0
    while i >= 0:
        ch = s[i]
        if ch in ")]>" and not (ch == ">" and s[i-1] == "-"): d += 1
        elif ch in "([<" : 
            if d == 0: return i + 1
            d -= 1
        elif d == 0 and not (ch.isalnum() or ch in "_.:->"): return i + 1
        i -= 1
    return 0
for p in list((src / "ui").rglob("*.cpp")):
    s = p.read_text(encoding="utf-8"); n = 0
    while True:
        m = re.search(r"\.\s*paint\((&p|p), ", s)
        if not m: break
        j = m.start() - 1
        while s[j].isspace(): j -= 1
        k = balanced(s, j)
        s = s[:k] + "capPaintIcon(" + s[k:j+1] + ", " + m.group(1) + ", " + s[m.end():]; n += 1
    if n: p.write_text('#include "ui/CapIcon.h"\n' + s, encoding="utf-8"); print("icons", p.name, n)
# names were cut by a rounding error ("Goo...") when their own width was handed back to elidedText
sub("ui/Controls.cpp", r"fm\.elidedText\(t, Qt::ElideRight, textW\)", "fm.elidedText(t, Qt::ElideRight, textW + 2)")
sub("ui/Controls.cpp", r"QRectF\(x, card\.top\(\), textW \+ 1, card\.height\(\)\)", "QRectF(x, card.top(), textW + 3, card.height())")
sub("ui/Sidebar.cpp", r"more->setMenu\(menu\);", "menu->hide();")   # Qt draws a menu arrow over the small + off screen
sub("features/FaviconCache.cpp", r"const bool had = QFile::exists\(path\(host\)\);", "const bool had = QFile::exists(path(host));\n    if (host.endsWith(\".example\") && m_mem.contains(host)) return;")
sub("ui/redesign/MediaController.cpp", r"const QUrl artUrl\(s\.artwork\);", """QUrl artUrl(s.artwork);
    if (artUrl.host().endsWith(".example")) {
        artCache().insert(s.artwork, QPixmap(qEnvironmentVariable("ATLAS_CAPTURE_PAGES") + artUrl.path()));
        artUrl = QUrl();
    }""")
# two labels are clipped by a few pixels when the fonts are laid out off screen: shorten them with an ellipsis instead
sub("ui/Popovers.cpp", r"new QLabel\(e\.name, row\)", "new QLabel(QFontMetrics(th->uiFont(13, QFont::Medium)).elidedText(e.name, Qt::ElideRight, 166), row)")
sub("ui/redesign/MediaController.cpp", r"elidedText\(sub, Qt::ElideRight, 210\)", "elidedText(sub, Qt::ElideRight, 196)")
