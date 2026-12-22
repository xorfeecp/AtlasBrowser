#include "features/Extensions.h"
#include "core/ComUtil.h"
#include <QUrlQuery>
#include "features/ExtensionCompat.h"
#include "features/CrxInstaller.h"
#include "core/Engine.h"
#include "core/WebView.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QTimer>
#include <memory>

namespace sb {

Extensions* Extensions::instance() {
    static Extensions* e = new Extensions;
    return e;
}

static QString registryPath(const QString& profileId) {
    return QDir(Engine::profileDir(profileId)).filePath("atlas_extensions.json");
}

QHash<QString, QPair<QString, bool>> Extensions::registry(const QString& profileId) const {
    QHash<QString, QPair<QString, bool>> out;
    QFile f(registryPath(profileId));
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    for (auto it = o.begin(); it != o.end(); ++it) {
        const QJsonObject e = it.value().toObject();
        out.insert(it.key(), {e.value("folder").toString(), e.value("enabled").toBool(true)});
    }
    return out;
}

static void writeRegistry(const QString& profileId, const QHash<QString, QPair<QString, bool>>& reg) {
    QJsonObject o;
    for (auto it = reg.begin(); it != reg.end(); ++it)
        o.insert(it.key(), QJsonObject{{"folder", it.value().first}, {"enabled", it.value().second}});
    QSaveFile f(registryPath(profileId));      // atomic: never a half-written registry
    if (!f.open(QIODevice::WriteOnly)) return;
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    f.commit();
}

void Extensions::remember(const QString& profileId, const QString& id, const QString& folder, bool enabled) {
    if (id.isEmpty()) return;
    auto reg = registry(profileId);
    reg.insert(id, {folder.isEmpty() ? reg.value(id).first : folder, enabled});
    writeRegistry(profileId, reg);
}

void Extensions::forget(const QString& profileId, const QString& id) {
    auto reg = registry(profileId);
    if (reg.remove(id)) writeRegistry(profileId, reg);
}

QString Extensions::folderFor(const QString& profileId, const QString& id) const {
    const QString f = registry(profileId).value(id).first;
    if (!f.isEmpty() && QFileInfo::exists(QDir(f).filePath("manifest.json"))) return f;
    const QString perProfile = QDir(Engine::profileDir(profileId)).filePath("Extensions/" + id);
    if (QFileInfo::exists(QDir(perProfile).filePath("manifest.json"))) return perProfile;
    return CrxInstaller::folderForId(id);
}

QString Extensions::manifestOptions(const QString& folder) {
    QFile f(QDir(folder).filePath("manifest.json"));
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonObject m = QJsonDocument::fromJson(f.readAll()).object();
    QString p = m.value("options_ui").toObject().value("page").toString();
    if (p.isEmpty()) p = m.value("options_page").toString();
    return p;
}

static QWidget* serviceHolder();

// ---------------------------------------------------------------- bridge
// One hidden view per profile, used one request at a time: it opens the extension's atlas-compat/bridge.html with the
// request in the fragment and polls window.__atlasResult (3 s at most).
void Extensions::bridge(const QString& profileId, const QString& id, const QString& op, const QUrl& page,
                        const QString& command, std::function<void(const QJsonObject&)> done) {
    m_bridgeQueue.push_back({profileId, id, op, page, command, std::move(done)});
    if (m_bridgeQueue.size() == 1) runBridge();
}

void Extensions::runBridge() {
    if (m_bridgeQueue.isEmpty()) return;
    const BridgeReq r = m_bridgeQueue.first();
    QPointer<WebView> v = m_bridgeView.value(r.profileId);
    if (!v) {
        WebView::Options o;
        o.profileId = r.profileId;
        o.fixedZoom = true;
        v = new WebView(std::move(o), serviceHolder());
        v->resize(64, 64);
        m_bridgeView.insert(r.profileId, v);
    }
    QPointer<Extensions> self(this);
    auto finish = [self](const QJsonObject& res) {
        if (!self || self->m_bridgeQueue.isEmpty()) return;
        auto req = self->m_bridgeQueue.takeFirst();
        if (req.done) req.done(res);
        QTimer::singleShot(0, self, [self] { if (self) self->runBridge(); });
    };
    auto go = [self, v, r, finish] {
        if (!v) { finish({{"ok", false}, {"error", "no view"}}); return; }
        static int s_seq = 0;
        const QString n = QString::number(++s_seq);
        QUrlQuery q;
        q.addQueryItem("n", n);
        q.addQueryItem("op", r.op);
        q.addQueryItem("url", r.page.toString());
        if (!r.command.isEmpty()) q.addQueryItem("command", r.command);
        const QUrl u(QStringLiteral("chrome-extension://%1/%2#%3").arg(r.id, ExtensionCompat::bridgePath(),
                                                                       q.toString(QUrl::FullyEncoded)));
        v->navigate(u);
        auto tries = std::make_shared<int>(0);
        auto poll = std::make_shared<std::function<void()>>();
        *poll = [v, tries, poll, finish, n] {
            if (!v) { finish({{"ok", false}, {"error", "view gone"}}); return; }
            v->executeScript(QStringLiteral("JSON.stringify(window.__atlasResult||null)"), [v, tries, poll, finish, n](const QString& json) {
                const QJsonValue val = com::decodeScriptResult(json);
                QJsonObject o = QJsonDocument::fromJson(val.toString().toUtf8()).object();
                if (o.value("n").toString() == n) { o.remove("n"); finish(o); return; }   // this request's answer, not an older one
                if (++*tries > 30) { finish({{"ok", false}, {"error", "timed out"}}); return; }
                QTimer::singleShot(100, v, *poll);
            });
        };
        QTimer::singleShot(120, v, *poll);
    };
    if (v->isReady()) go();
    else {
        auto conn = std::make_shared<QMetaObject::Connection>();
        *conn = connect(v, &WebView::ready, this, [conn, go] { QObject::disconnect(*conn); go(); });
    }
}

// ---------------------------------------------------------------- service view
static QWidget* serviceHolder() {
    static QPointer<QWidget> holder;
    if (!holder) {
        holder = new QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint);
        holder->setAttribute(Qt::WA_DontShowOnScreen);
        holder->resize(320, 240);
        (void)holder->winId();
    }
    return holder;
}

void Extensions::touchService(const QString& profileId) {
    WebView* v = m_service.value(profileId);
    if (!v) return;
    // Release the hidden view a minute after the last use (one timer per view, restarted on every call).
    auto* t = v->findChild<QTimer*>("svcIdle");
    if (!t) {
        t = new QTimer(v);
        t->setObjectName("svcIdle");
        t->setSingleShot(true);
        t->setInterval(60 * 1000);
        connect(t, &QTimer::timeout, v, &QObject::deleteLater);
    }
    t->start();
}

void Extensions::withProfileView(const QString& profileId, std::function<void(WebView*)> fn) {
    if (viewProvider) {
        if (WebView* v = viewProvider(profileId); v && v->isReady()) { fn(v); return; }
    }
    QPointer<WebView> v = m_service.value(profileId);
    if (!v) {
        WebView::Options o;
        o.profileId = profileId;
        o.fixedZoom = true;
        v = new WebView(std::move(o), serviceHolder());
        v->resize(320, 240);
        m_service.insert(profileId, v);
    }
    touchService(profileId);
    if (v->isReady()) { fn(v); return; }
    auto conn = std::make_shared<QMetaObject::Connection>();
    *conn = connect(v, &WebView::ready, this, [v, fn, conn] {
        QObject::disconnect(*conn);
        if (v) fn(v);
    });
}

// ---------------------------------------------------------------- operations
void Extensions::list(const QString& profileId, std::function<void(bool, const QList<Info>&)> done) {
    QPointer<Extensions> self(this);
    withProfileView(profileId, [self, profileId, done](WebView* v) {
        v->listExtensions([self, profileId, done](bool ok, QList<WebView::ExtensionInfo> list) {
            if (!self) return;
            QList<Info> out;
            for (const auto& e : list) {
                // The engine's own component extensions (Edge's clipboard helper and PDF viewer) are part of WebView2:
                // they have no icon, can't really be removed, and aren't something the user installed.
                if (e.id == "dgiklkfkllikcanfonkcabmbdfmgleag" || e.id == "mhjfbmdgcfjbbpaeojofohoefgiehjai") continue;
                Info i;
                i.id = e.id;
                i.enabled = e.enabled;
                i.folder = self->folderFor(profileId, e.id);
                i.name = e.name;
                if (!i.folder.isEmpty()) {
                    const QString mn = CrxInstaller::manifestName(i.folder);
                    if (i.name.isEmpty() || i.name.startsWith("__MSG_")) i.name = mn;
                    i.popup = CrxInstaller::manifestPopup(i.folder);
                    i.options = manifestOptions(i.folder);
                    i.sidePanel = CrxInstaller::manifestSidePanel(i.folder);
                    i.actionShortcut = CrxInstaller::manifestActionShortcut(i.folder);
                    i.commands = CrxInstaller::manifestCommands(i.folder);
                    i.hasAction = CrxInstaller::manifestHasAction(i.folder);
                    i.compat = ExtensionCompat::isApplied(i.folder);
                    i.icon = CrxInstaller::manifestIcon(i.folder);
                }
                if (i.name.isEmpty()) i.name = e.id;
                out << i;
            }
            self->m_cache.insert(profileId, out);
            done(ok, out);
        });
    });
}

void Extensions::refresh(const QString& profileId) {
    QPointer<Extensions> self(this);
    list(profileId, [self, profileId](bool, const QList<Info>&) { if (self) emit self->changed(profileId); });
}

void Extensions::install(const QString& profileId, const QString& folder, std::function<void(bool, const QString&)> done) {
    // Quiet shim for clicks / commands (store copies only). If the engine refuses the adapted copy, the shim comes off
    // and the extension is loaded exactly as it came, so the layer can never cost someone an extension.
    const bool shimmed = ExtensionCompat::apply(folder);
    QPointer<Extensions> self(this);
    auto finish = [self, profileId, folder, done](bool ok, const QString& id, const QString& nameOrErr) {
        if (!self) return;
        if (ok) self->remember(profileId, id, folder, true);
        done(ok, nameOrErr);
        self->refresh(profileId);
    };
    withProfileView(profileId, [folder, shimmed, finish](WebView* v) {
        QPointer<WebView> pv(v);
        v->installExtension(folder, [pv, folder, shimmed, finish](bool ok, const QString& id, const QString& nameOrErr) {
            if (ok || !shimmed || !pv || !ExtensionCompat::revert(folder)) { finish(ok, id, nameOrErr); return; }
            qWarning("extension: engine refused the adapted copy (%s); loading it unchanged", qPrintable(nameOrErr));
            pv->installExtension(folder, finish);
        });
    });
}

void Extensions::setEnabled(const QString& profileId, const QString& id, bool on, std::function<void(bool)> done) {
    QPointer<Extensions> self(this);
    withProfileView(profileId, [self, profileId, id, on, done](WebView* v) {
        v->setExtensionEnabled(id, on, [self, profileId, id, on, done](bool ok) {
            if (!self) return;
            if (ok) self->remember(profileId, id, QString(), on);
            if (done) done(ok);
            self->refresh(profileId);
        });
    });
}

void Extensions::remove(const QString& profileId, const QString& id, std::function<void(bool)> done) {
    QPointer<Extensions> self(this);
    withProfileView(profileId, [self, profileId, id, done](WebView* v) {
        v->removeExtension(id, [self, profileId, id, done](bool ok) {
            if (!self) return;
            if (ok) self->forget(profileId, id);
            if (done) done(ok);
            self->refresh(profileId);
        });
    });
}

// Launch: compare the folders on disk (registry + Extensions/ dirs) with what the profile reports and load the
// missing, enabled ones. Already-loaded extensions are left alone (WebView2 restores them itself).
void Extensions::syncOnLaunch(const QString& profileId) {
    if (profileId.isEmpty() || m_synced.contains(profileId)) return;
    m_synced.insert(profileId);
    QPointer<Extensions> self(this);
    list(profileId, [self, profileId](bool ok, const QList<Info>& loaded) {
        if (!self || !ok) return;
        QSet<QString> have;
        for (const auto& i : loaded) have.insert(i.id);
        auto reg = self->registry(profileId);
        // Folders named after a store id in either Extensions directory count as installed for this profile once
        // the registry knows them; unknown folders in the per-profile directory are adopted.
        const QString perProfile = QDir(Engine::profileDir(profileId)).filePath("Extensions");
        for (const QFileInfo& fi : QDir(perProfile).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (!reg.contains(fi.fileName()) && QFileInfo::exists(QDir(fi.absoluteFilePath()).filePath("manifest.json")))
                reg.insert(fi.fileName(), {fi.absoluteFilePath(), true});
        int pending = 0;
        for (auto it = reg.begin(); it != reg.end(); ++it) {
            if (!it.value().second || have.contains(it.key())) continue;
            const QString folder = it.value().first.isEmpty() ? self->folderFor(profileId, it.key()) : it.value().first;
            if (folder.isEmpty() || !QFileInfo::exists(QDir(folder).filePath("manifest.json"))) continue;
            ++pending;
            self->withProfileView(profileId, [self, profileId, folder](WebView* v) {
                QPointer<WebView> pv(v);
                v->installExtension(folder, [self, pv, profileId, folder](bool ok2, const QString& id, const QString&) {
                    if (self && ok2) { self->remember(profileId, id, folder, true); return; }
                    // Refused with the shim on: load it unchanged instead (see install()).
                    if (self && pv && ExtensionCompat::revert(folder))
                        pv->installExtension(folder, [self, profileId, folder](bool ok3, const QString& id3, const QString&) {
                            if (self && ok3) self->remember(profileId, id3, folder, true);
                        });
                });
            });
        }
        // Whatever the profile already has gets into the registry too, so the toolbar knows its folder next time.
        for (const auto& i : loaded)
            if (!reg.contains(i.id) && !i.folder.isEmpty()) self->remember(profileId, i.id, i.folder, i.enabled);
        // Keep the compatibility shim on every store copy (an update replaces the folder); WebView2 reads the
        // folder again at the next start, so an extension installed before this version gets it then.
        for (const auto& i : loaded) if (!i.folder.isEmpty()) ExtensionCompat::apply(i.folder);
        if (pending) QTimer::singleShot(1500, self, [self, profileId] { if (self) self->refresh(profileId); });
        else emit self->changed(profileId);
    });
}

} // namespace sb
