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
