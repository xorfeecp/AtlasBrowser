#pragma once
#include "features/Importers.h"   // ImportReport
#include <QColor>
#include <QList>
#include <QString>
#include <functional>

namespace sb {

class WebView;

// One-click "Import Everything from Firefox".
//
// Scope and consent: this runs only on the LOCAL machine, against the current
// user's own default Firefox profile, and only for the categories the user
// ticks in the onboarding dialog (or names via `> import firefox`). Nothing is
// sent anywhere; imported data lands in this user's own SearchBrowser store,
// WebView2 profile and Windows Credential Manager.
//
// Saved logins are decrypted through Firefox's own NSS library (nss3.dll from
// the Firefox install), exactly as Chromium's importer does — not by a
// hand-rolled key4.db/3DES routine. If Firefox isn't installed, or a Primary
// Password is set, password import is skipped and reported, and the rest still
// runs.
class FirefoxImporter {
public:
    struct Detection {
        bool found = false;
        QString profilePath;     // ...\Profiles\xxxx.default-release
        QString profileName;     // "default-release"
        int tabs = 0;
        int bookmarks = 0;
        int cookies = 0;
        int logins = 0;          // -1 => locked by a Primary Password
        bool primaryPassword = false;
    };
    struct ProfileInfo { QString name, path; bool isDefault = false; };

    struct Options {
        bool sessions = true;
        bool bookmarks = true;   // bookmarks + toolbar pins + history
        bool cookies = true;
        bool logins = true;
        QString profilePath;       // Firefox profile to read (empty = the detected default)
        QString targetProfileId;   // SearchBrowser profile that receives the data (empty = the active one)
    };

    // Fast pre-scan for the dialog: locates the profile and counts each category.
    static Detection detect(const QString& profilePath = {});
    static QList<ProfileInfo> listProfiles();      // parsed from profiles.ini

    // Decrypted credential (held only transiently, then handed to Credential Manager).
    struct Login { QString origin, username, password; };
    struct Cookie {
        QString host, name, value, path;
        qint64 expiry = 0;       // unix seconds; 0 = session cookie
        bool secure = false, httpOnly = false;
        int sameSite = -1;       // Firefox: 0 none, 1 lax, 2 strict
    };

    // Progress is reported as (stage text, percent 0-100).
    using Progress = std::function<void(const QString&, int)>;

    // Runs the file-side work (copy locked DBs, parse places/cookies/sessions,
    // decrypt logins, write Credential Manager, write bookmarks/history/pins into
    // `spaceId`). Fills `outCookies` and `outSessionUrls` for the caller to apply
    // on the UI thread (cookies need a WebView on the target profile; sessions
    // open as tabs). Safe to call off the UI thread.
    static ImportReport run(const Detection& det, const Options& opts, const QString& spaceId,
                            QList<Cookie>& outCookies, QList<QList<QString>>& outSessionTabs,
                            const Progress& progress = {});

    // UI-thread side: inject cookies into the target profile via
    // ICoreWebView2CookieManager. `done(count)` is called when finished.
    static void injectCookies(WebView* viewOnTargetProfile, const QList<Cookie>& cookies,
                              std::function<void(int)> done);

    static QColor firefoxColor() { return QColor("#E66000"); }

private:
    static QString findDefaultProfile(QString* name);
    static QString firefoxInstallDir();               // for nss3.dll
    static QString copyLocked(const QString& src);    // -> %TEMP%\SearchBrowserImport\<name>
    static QList<Login> readLogins(const QString& profilePath, bool* primaryPassword);
    static int saveLoginsToCredentialManager(const QList<Login>& logins);
};

} // namespace sb
