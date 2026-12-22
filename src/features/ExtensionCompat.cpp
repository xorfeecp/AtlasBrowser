#include "features/ExtensionCompat.h"
#include "app/Paths.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace sb::ExtensionCompat {

namespace {

// Runs inside the extension's service worker before its own code. Keeps every listener the extension registers on
// action.onClicked / browserAction.onClicked and commands.onCommand, and calls them when Atlas's bridge page asks.
const char* kCompatJs = R"JS(/* Atlas compatibility layer: delivers toolbar clicks and keyboard commands WebView2 can't. */
(function () {
  if (self.__atlasCompat) return;
  var A = self.__atlasCompat = { click: [], command: [] };
  function hook(ev, list) {
    if (!ev || !ev.addListener) return;
    var add = ev.addListener.bind(ev), rem = ev.removeListener ? ev.removeListener.bind(ev) : null;
    ev.addListener = function (fn) { if (list.indexOf(fn) < 0) list.push(fn); try { return add(fn); } catch (e) {} };
    if (rem) ev.removeListener = function (fn) { var i = list.indexOf(fn); if (i >= 0) list.splice(i, 1); try { return rem(fn); } catch (e) {} };
    var has = ev.hasListener ? ev.hasListener.bind(ev) : null;
    ev.hasListener = function (fn) { return list.indexOf(fn) >= 0 || (has ? has(fn) : false); };
  }
  try { var act = chrome.action || chrome.browserAction; if (act) hook(act.onClicked, A.click); } catch (e) {}
  try { if (chrome.commands) hook(chrome.commands.onCommand, A.command); } catch (e) {}
  chrome.runtime.onMessage.addListener(function (m, sender, reply) {
    if (!m || !m.__atlasHost || !sender || sender.id !== chrome.runtime.id) return;
    var n = 0;
    if (m.__atlasHost === 'click') A.click.forEach(function (fn) { try { fn(m.tab); n++; } catch (e) { console.error(e); } });
    else if (m.__atlasHost === 'command') A.command.forEach(function (fn) { try { fn(m.command, m.tab); n++; } catch (e) { console.error(e); } });
    reply({ ok: true, listeners: n });
  });
})();
)JS";

// The page Atlas opens (hidden) to ask the worker for something. Its result lands in window.__atlasResult.
const char* kBridgeHtml = R"HTML(<!doctype html><meta charset="utf-8"><title>Atlas</title><script src="bridge.js"></script>
)HTML";

const char* kBridgeJs = R"JS(/* Atlas bridge page: asks this extension's worker on behalf of the browser. */
(function () {
  /* Each request comes as a new fragment with its own number n; the page answers every one (a fragment change doesn't
     reload the page, so it listens for hashchange too) and tags the answer with n so the browser never reads an old one. */
  function run() {
    var q = new URLSearchParams(location.hash.slice(1));
    var op = q.get('op'), url = q.get('url') || '', n = q.get('n') || '';
    function done(r) { r = r || {}; r.n = n; window.__atlasResult = r; }
    function findTab(cb) {
      if (!chrome.tabs || !chrome.tabs.query) return cb(null);
      chrome.tabs.query({}, function (tabs) {
        tabs = tabs || [];
        var t = tabs.filter(function (x) { return x.url === url; })[0]
             || tabs.filter(function (x) { return url && x.url && x.url.split('#')[0] === url.split('#')[0]; })[0] || null;
        if (t) t.active = true;
        cb(t || (url ? { id: -1, url: url, active: true, windowId: -1, index: 0 } : null));
      });
    }
    var act = chrome.action || chrome.browserAction;
    if (op === 'badge') {
      if (!act || !act.getBadgeText) return done({ ok: false, error: 'no action api' });
      findTab(function (t) {
        var d = t && t.id >= 0 ? { tabId: t.id } : {};
        act.getBadgeText(d, function (text) {
          var r = { ok: true, text: text || '' };
          if (!act.getBadgeBackgroundColor) return done(r);
          act.getBadgeBackgroundColor(d, function (c) { r.color = c; done(r); });
        });
      });
    } else if (op === 'click' || op === 'command') {
      findTab(function (t) {
        chrome.runtime.sendMessage({ __atlasHost: op, tab: t, command: q.get('command') || '' }, function (r) {
          void chrome.runtime.lastError;
          done(r ? Object.assign({}, r) : { ok: false, error: 'no answer from the extension' });
        });
      });
    } else if (op) done({ ok: false, error: 'unknown op' });
  }
  window.addEventListener('hashchange', run);
  run();
})();
)JS";

bool writeFile(const QString& path, const QByteArray& data) {
    QFile f(path);
    if (f.exists() && f.open(QIODevice::ReadOnly) && f.readAll() == data) return true;
    f.close();
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    return f.write(data) == data.size();
}

bool insideAtlasData(const QString& folder) {
    const QString root = QDir::cleanPath(QFileInfo(Paths::dataRoot()).absoluteFilePath()).toLower();
    const QString f = QDir::cleanPath(QFileInfo(folder).absoluteFilePath()).toLower();
    return f.startsWith(root + "/");
}

} // namespace

QString bridgePath() { return QStringLiteral("atlas-compat/bridge.html"); }

// The loader sits beside the extension's own worker (same folder), so everything the worker resolves against its own
// address (importScripts('lib.js'), fetch('data.json'), self.location) still finds the extension's files. 0.4.0 put it
// in atlas-compat/sw.js, which broke workers that import a relative path; apply() moves such copies.
static const QLatin1String kLoaderName("atlas-compat-sw.js");
static const QLatin1String kOldLoader("atlas-compat/sw.js");

static bool isLoader(const QString& path) { return path.endsWith(kLoaderName) || path == kOldLoader; }

static QString loaderFor(const QString& original) {
    QString o = original;
    while (o.startsWith('/')) o.remove(0, 1);
    const int slash = o.lastIndexOf('/');
    return slash < 0 ? QString(kLoaderName) : o.left(slash + 1) + kLoaderName;
}

bool isApplied(const QString& folder) {
    QFile f(QDir(folder).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QJsonObject bg = QJsonDocument::fromJson(f.readAll()).object().value("background").toObject();
    return isLoader(bg.value("service_worker").toString());
}

bool apply(const QString& folder, QString* why) {
    auto fail = [why](const QString& w) { if (why) *why = w; return false; };
    if (!insideAtlasData(folder)) return fail(QStringLiteral("not in Atlas's Extensions folder (left as it is)"));
    QDir dir(folder);
    QFile mf(dir.filePath("manifest.json"));
    if (!mf.open(QIODevice::ReadOnly)) return fail(QStringLiteral("no manifest.json"));
    QByteArray raw = mf.readAll();
    mf.close();
    if (raw.startsWith("\xEF\xBB\xBF")) raw.remove(0, 3);
    QJsonParseError err{};
    QJsonObject m = QJsonDocument::fromJson(raw, &err).object();
    if (err.error != QJsonParseError::NoError) return fail(QStringLiteral("manifest.json doesn't parse"));
    if (m.value("manifest_version").toInt() != 3) return fail(QStringLiteral("not Manifest V3"));
    if (!dir.mkpath("atlas-compat")) return fail(QStringLiteral("can't write to the folder"));

    // The original worker: from atlas-compat/original.json once applied, else from the manifest.
    QJsonObject bg = m.value("background").toObject();
    const QString current = bg.value("service_worker").toString();
    QString original = current;
    const bool module = bg.value("type").toString() == QLatin1String("module");
    if (isLoader(current)) {
        QFile of(dir.filePath("atlas-compat/original.json"));
        if (!of.open(QIODevice::ReadOnly)) return fail(QStringLiteral("shim present but the original worker is unknown"));
        original = QJsonDocument::fromJson(of.readAll()).object().value("service_worker").toString();
    } else {
        writeFile(dir.filePath("atlas-compat/original.json"),
                  QJsonDocument(QJsonObject{{"service_worker", original}, {"type", bg.value("type")}}).toJson());
    }
    const QString loader = loaderFor(original);
    const QString abs = original.isEmpty() ? QString() : (original.startsWith('/') ? original : "/" + original);
    QByteArray sw;
    if (module) {
        sw = "import '/atlas-compat/compat.js';\n";
        if (!abs.isEmpty()) sw += "import '" + abs.toUtf8() + "';\n";
    } else {
        sw = "importScripts('/atlas-compat/compat.js'";
        if (!abs.isEmpty()) sw += ", '" + abs.toUtf8() + "'";
        sw += ");\n";
    }
    if (!writeFile(dir.filePath("atlas-compat/compat.js"), kCompatJs) || !writeFile(dir.filePath(loader), sw)
        || !writeFile(dir.filePath("atlas-compat/bridge.html"), kBridgeHtml) || !writeFile(dir.filePath("atlas-compat/bridge.js"), kBridgeJs))
        return fail(QStringLiteral("can't write the shim files"));
    if (current != loader) {
        bg.insert("service_worker", loader);
        m.insert("background", bg);
        if (!writeFile(dir.filePath("manifest.json"), QJsonDocument(m).toJson(QJsonDocument::Indented)))
            return fail(QStringLiteral("can't update manifest.json"));
    }
    if (current == kOldLoader) QFile::remove(dir.filePath(kOldLoader));
    return true;
}

bool revert(const QString& folder) {
    if (!insideAtlasData(folder) || !isApplied(folder)) return false;
    QDir dir(folder);
    QFile mf(dir.filePath("manifest.json"));
    if (!mf.open(QIODevice::ReadOnly)) return false;
    QJsonObject m = QJsonDocument::fromJson(mf.readAll()).object();
    mf.close();
    QJsonObject orig;
    QFile of(dir.filePath("atlas-compat/original.json"));
    if (of.open(QIODevice::ReadOnly)) orig = QJsonDocument::fromJson(of.readAll()).object();
    of.close();
    QJsonObject bg = m.value("background").toObject();
    const QString loader = bg.value("service_worker").toString();
    const QString sw = orig.value("service_worker").toString();
    if (sw.isEmpty()) bg.remove("service_worker"); else bg.insert("service_worker", sw);
    if (bg.isEmpty()) m.remove("background"); else m.insert("background", bg);
    if (!writeFile(dir.filePath("manifest.json"), QJsonDocument(m).toJson(QJsonDocument::Indented))) return false;
    if (loader.endsWith(kLoaderName)) QFile::remove(dir.filePath(loader));
    QDir(dir.filePath("atlas-compat")).removeRecursively();
    return true;
}

} // namespace sb::ExtensionCompat
