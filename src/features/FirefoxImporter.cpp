#include "features/FirefoxImporter.h"
#include "features/Vault.h"
#include "model/Workspace.h"
#include "features/Lz4.h"
#include "core/WebView.h"
#include "core/ComUtil.h"
#include "model/Workspace.h"
#include "storage/Database.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QHash>
#include <functional>

#include <windows.h>
#include <wincred.h>

namespace sb {

using namespace com;

static QString appData() {
    // %APPDATA% (Roaming). Don't derive it from AppDataLocation: without an organisation name that path is one level off.
    const QString env = qEnvironmentVariable("APPDATA");
    if (!env.isEmpty()) return QDir::fromNativeSeparators(env);
    QDir d(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));   // ...\AppData\Roaming
    return d.absolutePath();
}

// ---------------------------------------------------------------- profile
QString FirefoxImporter::findDefaultProfile(QString* name) {
    const QString base = appData() + "/Mozilla/Firefox";
    // installs.ini names the default profile for the installed build; prefer it.
    auto readDefaultFrom = [&](const QString& ini, const QString& section) -> QString {
        QSettings s(base + "/" + ini, QSettings::IniFormat);
        for (const QString& g : s.childGroups()) {
            if (!section.isEmpty() && !g.startsWith(section)) continue;
            s.beginGroup(g);
            const QString def = s.value("Default").toString();
            s.endGroup();
            if (!def.isEmpty()) return def;
        }
        return {};
    };
    QString rel = readDefaultFrom("installs.ini", "");

    QSettings profiles(base + "/profiles.ini", QSettings::IniFormat);
    if (rel.isEmpty()) {
        // profiles.ini: a [Profile#] with Default=1, else the first *.default-release.
        QString fallback;
        for (const QString& g : profiles.childGroups()) {
            if (!g.startsWith("Profile")) continue;
            profiles.beginGroup(g);
            const QString path = profiles.value("Path").toString();
            const bool def = profiles.value("Default").toInt() == 1;
            profiles.endGroup();
            if (def) { rel = path; break; }
            if (path.endsWith(".default-release") && fallback.isEmpty()) fallback = path;
        }
        if (rel.isEmpty()) rel = fallback;
    }
    if (rel.isEmpty()) return {};
    const QString full = QDir::isAbsolutePath(rel) ? rel : base + "/" + rel;
    if (name) *name = QString(rel).section('.', -1);
    return QDir(full).exists() ? QDir::toNativeSeparators(QDir(full).absolutePath()) : QString();
}

QString FirefoxImporter::firefoxInstallDir() {
    for (const auto& key : {QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Mozilla\\Mozilla Firefox"),
                            QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Mozilla\\Mozilla Firefox")}) {
        QSettings reg(key, QSettings::NativeFormat);
        const QString ver = reg.value("CurrentVersion").toString();
        if (!ver.isEmpty()) {
            QSettings main(key + "\\" + ver + "\\Main", QSettings::NativeFormat);
            const QString dir = main.value("Install Directory").toString();
            if (!dir.isEmpty() && QDir(dir).exists("nss3.dll")) return QDir::toNativeSeparators(dir);
        }
    }
    for (const auto& env : {"ProgramFiles", "ProgramFiles(x86)"}) {
        const QString d = qEnvironmentVariable(env) + "/Mozilla Firefox";
        if (QDir(d).exists("nss3.dll")) return QDir::toNativeSeparators(QDir(d).absolutePath());
    }
    return {};
}

QString FirefoxImporter::copyLocked(const QString& src) {
    QDir tmp(QDir::fromNativeSeparators(qEnvironmentVariable("TEMP")) + "/SearchBrowserImport");
    tmp.mkpath(".");
    const QString dst = tmp.filePath(QFileInfo(src).fileName());
    QFile::remove(dst);
    QFile::remove(dst + "-wal");
    QFile::remove(dst + "-shm");
    // Firefox keeps these open; a plain copy still succeeds (shared read).
    if (!QFile::copy(src, dst)) return {};
    // Recent writes (new bookmarks, fresh sign-ins) live in the write-ahead log until Firefox checkpoints it.
    if (QFile::exists(src + "-wal")) QFile::copy(src + "-wal", dst + "-wal");
    return dst;
}

// ---------------------------------------------------------------- detect
QList<FirefoxImporter::ProfileInfo> FirefoxImporter::listProfiles() {
    const QString base = appData() + "/Mozilla/Firefox";
    QList<ProfileInfo> out;
    QSettings ini(base + "/profiles.ini", QSettings::IniFormat);
    const QString def = findDefaultProfile(nullptr);
    for (const QString& g : ini.childGroups()) {
        if (!g.startsWith("Profile")) continue;
        ini.beginGroup(g);
        const QString name = ini.value("Name").toString();
        const QString path = ini.value("Path").toString();
        const bool rel = ini.value("IsRelative", 1).toInt() == 1;
        ini.endGroup();
        if (path.isEmpty()) continue;
        const QString full = QDir::toNativeSeparators(QDir(rel ? base + "/" + path : path).absolutePath());
        if (!QDir(full).exists()) continue;
        out.push_back({name.isEmpty() ? path.section('.', -1) : name, full, QDir::toNativeSeparators(def) == full});
    }
    return out;
}

FirefoxImporter::Detection FirefoxImporter::detect(const QString& profilePath) {
    Detection d;
    if (profilePath.isEmpty()) d.profilePath = findDefaultProfile(&d.profileName);
    else { d.profilePath = profilePath; d.profileName = QDir(profilePath).dirName().section('.', -1); }
    if (d.profilePath.isEmpty()) return d;
    d.found = true;

    // tabs from recovery.jsonlz4
    const QString rec = d.profilePath + "/sessionstore-backups/recovery.jsonlz4";
    if (QFile f(rec); f.open(QIODevice::ReadOnly)) {
        const auto doc = QJsonDocument::fromJson(lz4::decompressMozLz4(f.readAll()));
        for (const auto& w : doc.object().value("windows").toArray())
            d.tabs += w.toObject().value("tabs").toArray().size();
    }
    // counts from copies of the locked DBs
    const QString places = copyLocked(d.profilePath + "/places.sqlite");
    const QString cookies = copyLocked(d.profilePath + "/cookies.sqlite");
    const QString conn = "fx_detect";
    if (!places.isEmpty()) {
        { auto db = QSqlDatabase::addDatabase("QSQLITE", conn); db.setDatabaseName(places);
          if (db.open()) { QSqlQuery q(db);
              if (q.exec("SELECT COUNT(*) FROM moz_bookmarks WHERE type=1") && q.next()) d.bookmarks = q.value(0).toInt();
              db.close(); } }
        QSqlDatabase::removeDatabase(conn);
    }
    if (!cookies.isEmpty()) {
        { auto db = QSqlDatabase::addDatabase("QSQLITE", conn); db.setDatabaseName(cookies);
          if (db.open()) { QSqlQuery q(db);
              if (q.exec("SELECT COUNT(DISTINCT host) FROM moz_cookies") && q.next()) d.cookies = q.value(0).toInt();
              db.close(); } }
        QSqlDatabase::removeDatabase(conn);
    }
    // logins: count entries; mark locked if a Primary Password blocks NSS
    if (QFile lf(d.profilePath + "/logins.json"); lf.open(QIODevice::ReadOnly)) {
        const auto arr = QJsonDocument::fromJson(lf.readAll()).object().value("logins").toArray();
        d.logins = arr.size();
    }
    return d;
}

// ---------------------------------------------------------------- logins (NSS)
namespace {
struct SECItem { int type; unsigned char* data; unsigned int len; };
using NSS_Init_t = int (*)(const char*);
using NSS_Shutdown_t = int (*)();
using PK11_GetInternalKeySlot_t = void* (*)();
using PK11_FreeSlot_t = void (*)(void*);
using PK11_Authenticate_t = int (*)(void*, int, void*);
using PK11_CheckUserPassword_t = int (*)(void*, const char*);
using PK11SDR_Decrypt_t = int (*)(SECItem*, SECItem*, void*);
using SECITEM_FreeItem_t = void (*)(SECItem*, int);
} // namespace

QList<FirefoxImporter::Login> FirefoxImporter::readLogins(const QString& profilePath, bool* primaryPassword) {
    QList<Login> out;
    if (primaryPassword) *primaryPassword = false;
    const QString dir = firefoxInstallDir();
    if (dir.isEmpty()) return out;                 // Firefox not installed → can't decrypt
    QFile lf(profilePath + "/logins.json");
    if (!lf.open(QIODevice::ReadOnly)) return out;
    const auto logins = QJsonDocument::fromJson(lf.readAll()).object().value("logins").toArray();
    if (logins.isEmpty()) return out;

    // nss3.dll pulls in mozglue.dll etc. from the Firefox folder — search there.
    const std::wstring wdir = QDir::toNativeSeparators(dir).toStdWString();
    SetDllDirectoryW(wdir.c_str());
    QLibrary nss(dir + "/nss3.dll");
    if (!nss.load()) { SetDllDirectoryW(nullptr); return out; }

    auto fn = [&](const char* n) { return nss.resolve(n); };
    auto NSS_Init = reinterpret_cast<NSS_Init_t>(fn("NSS_Init"));
    auto NSS_Shutdown = reinterpret_cast<NSS_Shutdown_t>(fn("NSS_Shutdown"));
    auto GetSlot = reinterpret_cast<PK11_GetInternalKeySlot_t>(fn("PK11_GetInternalKeySlot"));
    auto FreeSlot = reinterpret_cast<PK11_FreeSlot_t>(fn("PK11_FreeSlot"));
    auto CheckPwd = reinterpret_cast<PK11_CheckUserPassword_t>(fn("PK11_CheckUserPassword"));
    auto Decrypt = reinterpret_cast<PK11SDR_Decrypt_t>(fn("PK11SDR_Decrypt"));
    auto FreeItem = reinterpret_cast<SECITEM_FreeItem_t>(fn("SECITEM_FreeItem"));
    if (!NSS_Init || !GetSlot || !Decrypt) { nss.unload(); SetDllDirectoryW(nullptr); return out; }

    const QByteArray cfg = ("sql:" + QDir::toNativeSeparators(profilePath)).toUtf8();
    if (NSS_Init(cfg.constData()) != 0) { nss.unload(); SetDllDirectoryW(nullptr); return out; }

    void* slot = GetSlot();
    // Empty password check: non-zero means a Primary Password is set → we can't proceed.
    if (slot && CheckPwd && CheckPwd(slot, "") != 0) {
        if (primaryPassword) *primaryPassword = true;
        if (FreeSlot) FreeSlot(slot);
        if (NSS_Shutdown) NSS_Shutdown();
        nss.unload(); SetDllDirectoryW(nullptr);
        return out;
    }

    auto decrypt = [&](const QString& b64) -> QString {
        const QByteArray in = QByteArray::fromBase64(b64.toLatin1());
        if (in.isEmpty()) return {};
        SECItem inItem{0, reinterpret_cast<unsigned char*>(const_cast<char*>(in.data())), unsigned(in.size())};
        SECItem outItem{0, nullptr, 0};
        if (Decrypt(&inItem, &outItem, nullptr) != 0) return {};
        const QString s = QString::fromUtf8(reinterpret_cast<char*>(outItem.data), int(outItem.len));
        if (FreeItem) FreeItem(&outItem, 0);
        return s;
    };

    for (const auto& v : logins) {
        const auto o = v.toObject();
        Login l;
        l.origin = o.value("hostname").toString();
        l.username = decrypt(o.value("encryptedUsername").toString());
        l.password = decrypt(o.value("encryptedPassword").toString());
        if (!l.origin.isEmpty() && !l.password.isEmpty()) out.push_back(l);
    }

    if (slot && FreeSlot) FreeSlot(slot);
    if (NSS_Shutdown) NSS_Shutdown();
    nss.unload();
    SetDllDirectoryW(nullptr);
    return out;
}

int FirefoxImporter::saveLoginsToCredentialManager(const QList<Login>& logins) {
    // Note: WebView2 has no public API to write into its own autofill store, so
    // these go into the Windows Credential Manager vault (Generic credentials)
    // where the user can see and use them. WebView2 won't auto-fill from here.
    int n = 0;
    for (const auto& l : logins) {
        const std::wstring target = (QStringLiteral("SearchBrowser (Firefox import): ") + l.origin +
                                     (l.username.isEmpty() ? QString() : " — " + l.username)).toStdWString();
        const std::wstring user = l.username.toStdWString();
        const QByteArray pw = l.password.toUtf8();

        CREDENTIALW cred{};
        cred.Type = CRED_TYPE_GENERIC;
        cred.TargetName = const_cast<LPWSTR>(target.c_str());
        cred.CredentialBlobSize = DWORD(pw.size());
        cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char*>(pw.constData()));
        cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
        cred.UserName = user.empty() ? nullptr : const_cast<LPWSTR>(user.c_str());
        if (CredWriteW(&cred, 0)) ++n;
    }
    return n;
}

// ---------------------------------------------------------------- run
ImportReport FirefoxImporter::run(const Detection& det, const Options& opts, const QString& spaceId,
                                  QList<Cookie>& outCookies, QList<QList<QString>>& outSessionTabs,
                                  const Progress& progress) {
    ImportReport rep;
    auto step = [&](const QString& s, int pct) { if (progress) progress(s, pct); };
    auto* ws = Workspace::instance();

    // 1. Bookmarks, toolbar pins, history
    if (opts.bookmarks) {
        step(QObject::tr("Bookmarks, pins & history…"), 10);
        const QString places = copyLocked(det.profilePath + "/places.sqlite");
        if (!places.isEmpty()) {
            { auto db = QSqlDatabase::addDatabase("QSQLITE", "fx_places"); db.setDatabaseName(places);
              if (db.open()) {
                  const QString root = ws->addFolder(spaceId, QObject::tr("Firefox Bookmarks")).id;
                  ws->markBookmarkRoot(root);                 // shown in the Bookmarks drawer, never in Pinned
                  ++rep.folders;
                  struct Node { int id, parent, type; QString title, url, guid; };
                  QList<Node> nodes;
                  QSqlQuery q(db);
                  q.exec("SELECT b.id, b.parent, b.type, b.title, p.url, b.guid FROM moz_bookmarks b"
                         " LEFT JOIN moz_places p ON b.fk = p.id ORDER BY b.parent, b.position");
                  while (q.next())
                      nodes.push_back({q.value(0).toInt(), q.value(1).toInt(), q.value(2).toInt(), q.value(3).toString(),
                                       q.value(4).toString(), q.value(5).toString()});
                  QHash<int, QList<int>> kids;       // parent id -> indexes into nodes
                  for (int i = 0; i < nodes.size(); ++i) kids[nodes[i].parent].push_back(i);
                  Database::transaction();
                  // Walk the tree: Firefox folders -> Pin folders, bookmarks -> pins. Toolbar items become favorites.
                  std::function<void(int, const QString&, bool)> walk = [&](int parentId, const QString& folderId, bool toolbar) {
                      for (int idx : kids.value(parentId)) {
                          const Node& n = nodes[idx];
                          if (n.type == 2) {            // folder
                              const QString title = n.title.isEmpty() ? QObject::tr("Folder") : n.title;
                              const bool special = n.guid.endsWith("_____");   // menu / toolbar / unfiled / mobile roots
                              QString sub = folderId;
                              if (!special) { sub = ws->addFolder(spaceId, title, folderId).id; ++rep.folders; }
                              else if (n.guid == "menu________") { sub = ws->addFolder(spaceId, QObject::tr("Bookmarks Menu")).id; ws->markBookmarkRoot(sub); }
                              else if (n.guid == "unfiled_____") { sub = ws->addFolder(spaceId, QObject::tr("Other Bookmarks")).id; ws->markBookmarkRoot(sub); }
                              walk(n.id, sub, toolbar || n.guid == "toolbar_____");
                          } else if (n.type == 1 && !n.url.isEmpty() && !n.url.startsWith("place:") && !n.url.startsWith("javascript:")) {
                              Database::exec("INSERT INTO bookmarks(title,url,folder,source,created) VALUES(?,?,?,?,?)",
                                             {n.title, n.url, "Firefox", "Firefox", QDateTime::currentSecsSinceEpoch()});
                              ++rep.bookmarks;
                              // Pinned Favorites only ever hold sites the user pins; imported bookmarks (toolbar included)
                              // stay in their folders inside the Bookmarks drawer.
                              Q_UNUSED(toolbar);
                              ws->addPin(spaceId, n.title.isEmpty() ? n.url : n.title, n.url, folderId, false);
                              ++rep.pins;
                          }
                      }
                  };
                  // moz_bookmarks id 1 is the invisible root; its children are the real roots.
                  walk(1, root, false);
                  q.exec("SELECT url, title, visit_count, last_visit_date FROM moz_places"
                         " WHERE visit_count > 0 ORDER BY frecency DESC LIMIT 8000");
                  while (q.next()) {
                      Database::exec("INSERT INTO history(url,title,visit_count,last_visit) VALUES(?,?,?,?)"
                                     " ON CONFLICT(url) DO UPDATE SET visit_count=history.visit_count+excluded.visit_count",
                                     {q.value(0), q.value(1), q.value(2), q.value(3).toLongLong() / 1000000});
                      ++rep.history;
                  }
                  Database::commit();
                  db.close();
              } }
            QSqlDatabase::removeDatabase("fx_places");
        }
    }

    // 2. Open tabs -> dedicated Space (caller opens the URLs)
    if (opts.sessions) {
        step(QObject::tr("Open tabs…"), 40);
        const QString rec = det.profilePath + "/sessionstore-backups/recovery.jsonlz4";
        if (QFile f(rec); f.open(QIODevice::ReadOnly)) {
            const auto doc = QJsonDocument::fromJson(lz4::decompressMozLz4(f.readAll()));
            for (const auto& wv : doc.object().value("windows").toArray()) {
                QList<QString> urls;
                for (const auto& tv : wv.toObject().value("tabs").toArray()) {
                    const auto entries = tv.toObject().value("entries").toArray();
                    const int idx = tv.toObject().value("index").toInt(entries.size()) - 1;
                    if (idx >= 0 && idx < entries.size()) {
                        const QString url = entries[idx].toObject().value("url").toString();
                        if (url.startsWith("http")) urls.push_back(url);
                    }
                }
                if (!urls.isEmpty()) outSessionTabs.push_back(urls);
            }
        }
    }

    // 3. Cookies -> handed back for UI-thread injection into WebView2
    if (opts.cookies) {
        step(QObject::tr("Website sessions…"), 60);
        const QString cookies = copyLocked(det.profilePath + "/cookies.sqlite");
        if (!cookies.isEmpty()) {
            { auto db = QSqlDatabase::addDatabase("QSQLITE", "fx_cookies"); db.setDatabaseName(cookies);
              if (db.open()) { QSqlQuery q(db);
                  q.exec("SELECT host,name,value,path,expiry,isSecure,isHttpOnly,sameSite FROM moz_cookies");
                  while (q.next()) {
                      Cookie c;
                      c.host = q.value(0).toString(); c.name = q.value(1).toString();
                      c.value = q.value(2).toString(); c.path = q.value(3).toString();
                      c.expiry = q.value(4).toLongLong(); if (c.expiry > 100000000000LL) c.expiry /= 1000;   // newer Firefox stores milliseconds c.secure = q.value(5).toBool();
                      c.httpOnly = q.value(6).toBool(); c.sameSite = q.value(7).toInt();
                      if (!c.host.isEmpty() && !c.name.isEmpty()) outCookies.push_back(c);
                  }
                  db.close(); } }
            QSqlDatabase::removeDatabase("fx_cookies");
        }
    }

    // 4. Saved logins via NSS -> the browser's DPAPI vault for this Space's profile (and Windows Credential Manager)
    if (opts.logins) {
        step(QObject::tr("Saved passwords…"), 80);
        bool locked = false;
        const auto logins = readLogins(det.profilePath, &locked);
        if (locked) {
            rep.error = QObject::tr("Passwords were skipped: a Firefox Primary Password is set.");
        } else if (logins.isEmpty() && det.logins > 0 && firefoxInstallDir().isEmpty()) {
            rep.error = QObject::tr("Passwords were skipped: Firefox (nss3.dll) isn't installed to decrypt them.");
        } else {
            const QString profile = Workspace::instance()->space(spaceId).profileId;
            rep.logins = Vault::importLogins(logins, profile.isEmpty() ? Workspace::instance()->currentSpace().profileId : profile);
            saveLoginsToCredentialManager(logins);
        }
    }

    // Clean up the temporary DB copies.
    QDir(QDir::fromNativeSeparators(qEnvironmentVariable("TEMP")) + "/SearchBrowserImport").removeRecursively();
    step(QObject::tr("Finishing…"), 95);
    return rep;
}

// ---------------------------------------------------------------- cookies
void FirefoxImporter::injectCookies(WebView* view, const QList<Cookie>& cookies, std::function<void(int)> done) {
    if (!view || !view->core()) { if (done) done(0); return; }
    auto wv2 = ComPtr<ICoreWebView2>(view->core()).as<ICoreWebView2_2>();
    ComPtr<ICoreWebView2CookieManager> mgr;
    if (wv2) wv2->get_CookieManager(mgr.put());
    if (!mgr) { if (done) done(0); return; }

    int n = 0;
    for (const auto& c : cookies) {
        ComPtr<ICoreWebView2Cookie> cookie;
        const std::wstring name = c.name.toStdWString(), value = c.value.toStdWString();
        const std::wstring domain = c.host.toStdWString(), path = (c.path.isEmpty() ? "/" : c.path).toStdWString();
        if (FAILED(mgr->CreateCookie(name.c_str(), value.c_str(), domain.c_str(), path.c_str(), cookie.put())) || !cookie)
            continue;
        if (c.expiry > 0) cookie->put_Expires(double(c.expiry));   // else: session cookie
        cookie->put_IsSecure(c.secure ? TRUE : FALSE);
        cookie->put_IsHttpOnly(c.httpOnly ? TRUE : FALSE);
        if (c.sameSite >= 0 && c.sameSite <= 2)
            cookie->put_SameSite(static_cast<COREWEBVIEW2_COOKIE_SAME_SITE_KIND>(c.sameSite));
        if (SUCCEEDED(mgr->AddOrUpdateCookie(cookie.get()))) ++n;
    }
    if (done) done(n);
}

} // namespace sb
