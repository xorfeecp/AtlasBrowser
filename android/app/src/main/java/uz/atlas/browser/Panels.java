package uz.atlas.browser;

import static uz.atlas.browser.Ui.*;

import android.app.DownloadManager;
import android.app.role.RoleManager;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.text.format.DateUtils;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.autofill.AutofillManager;
import android.webkit.CookieManager;
import android.webkit.WebStorage;
import android.webkit.WebView;
import android.widget.BaseAdapter;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import java.io.IOException;
import java.security.GeneralSecurityException;
import java.util.ArrayList;
import java.util.List;
import java.util.function.IntConsumer;

/** The screens that aren't a web page. */
final class Panels {

    // ---- home

    static View home(Main m) {
        ScrollView sc = new ScrollView(m);
        sc.setFillViewport(true);
        sc.setVerticalScrollBarEnabled(false);
        android.graphics.drawable.GradientDrawable sky = new android.graphics.drawable.GradientDrawable(
                android.graphics.drawable.GradientDrawable.Orientation.TOP_BOTTOM, new int[]{bgTop, bg});
        sc.setBackground(sky);
        LinearLayout all = column(m);
        all.setGravity(Gravity.CENTER_HORIZONTAL);
        all.setPadding(dp(12), dp(16), dp(12), dp(16));
        all.addView(new View(m), lp(1, 0, 3));
        LinearLayout name = new LinearLayout(m);
        name.setGravity(Gravity.CENTER);
        name.addView(icon(m, R.drawable.logo, accent), margins(lp(dp(44), dp(44), 0), 0, 0, 10, 0));
        name.addView(text(m, "Atlas", 36, 2, ink));
        all.addView(name);
        all.addView(new View(m), lp(1, 0, 2));

        List<Store.Item> tiles = m.store.tiles();
        for (int i = 0; i < tiles.size(); i += 4) {
            LinearLayout row = new LinearLayout(m);
            for (int j = i; j < i + 4; j++) row.addView(j < tiles.size() ? tile(m, tiles.get(j)) : new View(m), lp(0, H, 1));
            all.addView(row, margins(lp(W, H, 0), 0, 6, 0, 6));
        }
        if (!m.store.prefs.getBoolean("welcomed", false)) {
            LinearLayout card = column(m);
            card.setBackground(round(surface, 20));
            card.setClipToOutline(true);
            card.addView(new Row(m, R.drawable.ic_download, "Bring your things from Google", "Bookmarks and saved logins", null).tap(() -> google(m)));
            if (!isDefault(m)) card.addView(new Row(m, R.drawable.ic_check, "Make Atlas the default browser", "Links from other apps open here", null).tap(() -> makeDefault(m)));
            TextView no = text(m, "Hide this", 14, 1, muted);
            no.setGravity(Gravity.CENTER);
            no.setMinHeight(dp(48));
            no.setBackground(press(null, 0));
            no.setOnClickListener(v -> { m.store.prefs.edit().putBoolean("welcomed", true).apply(); card.setVisibility(View.GONE); });
            card.addView(no, lp(W, H, 0));
            all.addView(card, margins(lp(W, H, 0), 6, 18, 6, 0));
        }
        all.addView(new View(m), lp(1, 0, 3));
        sc.addView(all, fl(W, W, 0));
        return sc;
    }

    private static View tile(Main m, Store.Item i) {
        LinearLayout t = column(m);
        t.setGravity(Gravity.CENTER_HORIZONTAL);
        t.setPadding(dp(4), dp(6), dp(4), dp(6));
        t.setBackground(press(null, 18));
        FrameLayout box = new FrameLayout(m);
        box.setBackground(round(surface, 18));
        ImageView v = new ImageView(m);
        Runnable draw = () -> {
            android.graphics.Bitmap b = m.store.icon(i.url);
            v.setImageTintList(b == null ? android.content.res.ColorStateList.valueOf(muted) : null);
            if (b == null) v.setImageResource(R.drawable.ic_globe); else v.setImageBitmap(b);
        };
        draw.run();
        m.store.fetchIcon(i.url, draw);
        box.addView(v, fl(dp(28), dp(28), Gravity.CENTER));
        t.addView(box, lp(dp(58), dp(58), 0));
        TextView name = oneLine(text(m, i.title, 12, 1, muted));
        name.setGravity(Gravity.CENTER);
        t.addView(name, margins(lp(W, H, 0), 0, 8, 0, 0));
        t.setContentDescription(i.title);
        t.setOnClickListener(x -> m.go(i.url));
        t.setOnLongClickListener(x -> {
            Sheet s = m.sheet(i.title);
            s.body.addView(new Row(m, R.drawable.ic_add, "Open in new tab", null, null).tap(s.then(() -> m.open(i.url, true))));
            s.body.addView(new Row(m, R.drawable.ic_trash, "Remove bookmark", null, null).tap(s.then(() -> { m.store.unmark(i.url); m.refresh(m.cur); })));
            return true;
        });
        return t;
    }

    static View error(Main m, Tab t) {
        LinearLayout l = column(m);
        l.setGravity(Gravity.CENTER);
        l.setBackgroundColor(bg);
        l.setClickable(true);
        l.setPadding(dp(32), dp(24), dp(32), dp(24));
        l.addView(icon(m, R.drawable.logo, muted), lp(dp(48), dp(48), 0));
        TextView a = text(m, t.error, 20, 2, ink), b = text(m, t.errorText, 15, 0, muted);
        a.setGravity(Gravity.CENTER);
        b.setGravity(Gravity.CENTER);
        l.addView(a, margins(lp(W, H, 0), 0, 20, 0, 8));
        l.addView(b, margins(lp(W, H, 0), 0, 0, 0, 24));
        l.addView(action(m, "Try again", true, () -> {
            if (t.web == null) m.show(t);
            else if (t.web.getUrl() != null) t.web.reload();
            else t.web.loadUrl(t.url);
        }), lp(H, H, 0));
        return l;
    }

    // ---- bookmarks, history, downloads

    static void library(Main m, int which) {
        LinearLayout p = m.panel("Library", null);
        LinearLayout seg = new LinearLayout(m);
        seg.setBackground(round(field, 22));
        seg.setPadding(dp(4), dp(4), dp(4), dp(4));
        p.addView(seg, margins(lp(W, dp(48), 0), 16, 4, 16, 8));
        FrameLayout list = new FrameLayout(m);
        p.addView(list, lp(W, 0, 1));
        String[] names = {"Bookmarks", "History", "Downloads"};
        IntConsumer[] pick = new IntConsumer[1];
        pick[0] = i -> {
            for (int j = 0; j < 3; j++) {
                TextView t = (TextView) seg.getChildAt(j);
                t.setBackground(press(j == i ? round(surface, 18) : null, 18));
                t.setTextColor(j == i ? ink : muted);
                t.setSelected(j == i);
            }
            list.removeAllViews();
            list.addView(i == 2 ? downloads(m) : sites(m, i == 1));
        };
        for (int i = 0; i < 3; i++) {
            int at = i;
            TextView t = text(m, names[i], 14, 2, muted);
            t.setGravity(Gravity.CENTER);
            t.setOnClickListener(v -> pick[0].accept(at));
            seg.addView(t, lp(0, W, 1));
        }
        pick[0].accept(which);
    }

    private static View empty(Main m, String s) {
        TextView t = text(m, s, 15, 0, muted);
        t.setGravity(Gravity.CENTER);
        t.setPadding(dp(40), dp(40), dp(40), dp(40));
        return t;
    }

    private static View sites(Main m, boolean history) {
        List<Store.Item> all = history ? m.store.history() : m.store.marks();
        if (all.isEmpty()) return empty(m, history ? "Pages you open will be listed here for 90 days." : "Tap the star in the menu to keep a page here.");
        ListView l = new ListView(m);
        l.setDivider(null);
        l.setAdapter(new BaseAdapter() {
            @Override public int getCount() { return all.size(); }
            @Override public Object getItem(int i) { return all.get(i); }
            @Override public long getItemId(int i) { return i; }
            @Override public View getView(int i, View old, ViewGroup g) {
                Store.Item x = all.get(i);
                Row r = old != null ? (Row) old : new Row(m, 0, "", "", button(m, R.drawable.ic_close, "", () -> {}));
                String host = Parse.host(x.url);
                oneLine(r.title).setText(x.title == null || x.title.isEmpty() ? host : x.title);
                String more = history ? DateUtils.getRelativeTimeSpanString(Long.parseLong(x.extra)).toString() : x.extra;
                oneLine(r.sub).setText(more.isEmpty() ? host : host + "  ·  " + more);
                r.site(m.store.icon(x.url));
                View del = r.getChildAt(2);
                del.setContentDescription("Remove " + x.title);
                del.setOnClickListener(v -> {
                    if (history) m.store.forget(x.url); else m.store.unmark(x.url);
                    all.remove(x);
                    notifyDataSetChanged();
                });
                return r.tap(() -> { m.closePanel(); m.go(x.url); });
            }
        });
        return l;
    }

    private static View downloads(Main m) {
        List<Object[]> all = m.store.downloads();
        if (all.isEmpty()) return empty(m, "Files you download will be listed here. They are kept in the phone's Downloads folder.");
        DownloadManager dm = m.getSystemService(DownloadManager.class);
        ListView l = new ListView(m);
        l.setDivider(null);
        l.setAdapter(new BaseAdapter() {
            @Override public int getCount() { return all.size(); }
            @Override public Object getItem(int i) { return all.get(i); }
            @Override public long getItemId(int i) { return i; }
            @Override public View getView(int i, View old, ViewGroup g) {
                Object[] x = all.get(i);
                long job = (long) x[1];
                Row r = old != null ? (Row) old : new Row(m, R.drawable.ic_download, "", "", button(m, R.drawable.ic_close, "", () -> {}));
                oneLine(r.title).setText((String) x[2]);
                String[] s = {"Saved"};
                if (job != 0) s[0] = status(m, dm, job, () -> { if (l.isAttachedToWindow()) notifyDataSetChanged(); });
                r.sub.setText(s[0]);
                View del = r.getChildAt(2);
                del.setContentDescription("Remove " + x[2] + " from the list");
                del.setOnClickListener(v -> {
                    if (s[0].startsWith("Downloading") || s[0].startsWith("Waiting")) dm.remove(job); // the list entry goes, a finished file stays
                    m.store.removeDownload((long) x[0]);
                    all.remove(x);
                    notifyDataSetChanged();
                });
                return r.tap(() -> {
                    Uri at = job != 0 ? dm.getUriForDownloadedFile(job) : Uri.parse((String) x[4]);
                    if (at == null) { m.say("This file isn't here"); return; }
                    String type = job != 0 ? dm.getMimeTypeForDownloadedFile(job) : m.getContentResolver().getType(at);
                    if (((String) x[2]).toLowerCase(java.util.Locale.ROOT).endsWith(".apk")) type = "application/vnd.android.package-archive";
                    try { m.startActivity(new Intent(Intent.ACTION_VIEW).setDataAndType(at, type).addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_ACTIVITY_NEW_TASK)); }
                    catch (ActivityNotFoundException e) { m.say("No app on this phone opens this file"); }
                });
            }
        });
        return l;
    }

    private static String status(Main m, DownloadManager dm, long job, Runnable again) {
        try (Cursor c = dm.query(new DownloadManager.Query().setFilterById(job))) {
            if (c == null || !c.moveToNext()) return "Removed from the phone";
            int st = c.getInt(c.getColumnIndexOrThrow(DownloadManager.COLUMN_STATUS));
            long got = c.getLong(c.getColumnIndexOrThrow(DownloadManager.COLUMN_BYTES_DOWNLOADED_SO_FAR)), all = c.getLong(c.getColumnIndexOrThrow(DownloadManager.COLUMN_TOTAL_SIZE_BYTES));
            if (st == DownloadManager.STATUS_SUCCESSFUL) return android.text.format.Formatter.formatShortFileSize(m, all);
            if (st == DownloadManager.STATUS_FAILED) return "Didn't finish";
            Store.ui.postDelayed(again, 1000);
            return st == DownloadManager.STATUS_RUNNING ? all > 0 ? "Downloading, " + 100 * got / all + "%" : "Downloading" : "Waiting for a connection";
        }
    }

    // ---- settings

    private static TextView heading(Main m, String s) {
        TextView t = text(m, s, 13, 2, muted);
        t.setPadding(dp(20), dp(20), dp(20), dp(6));
        return t;
    }

    private static Row toggle(Main m, int res, String title, String sub, String key, Runnable then) {
        Switch w = new Switch(m);
        w.setChecked(m.store.prefs.getBoolean(key, true));
        w.setClickable(false);
        w.setFocusable(false);
        w.setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_NO);
        int[][] st = {{android.R.attr.state_checked}, {}};
        w.setThumbTintList(new android.content.res.ColorStateList(st, new int[]{accent, muted}));
        w.setTrackTintList(new android.content.res.ColorStateList(st, new int[]{accent, muted}));
        FrameLayout end = new FrameLayout(m);
        end.setPadding(dp(8), 0, dp(12), 0);
        end.addView(w);
        Row r = new Row(m, res, title, sub, end);
        r.setStateDescription(w.isChecked() ? "On" : "Off");
        return r.tap(() -> {
            w.toggle();
            r.setStateDescription(w.isChecked() ? "On" : "Off");
            m.store.prefs.edit().putBoolean(key, w.isChecked()).apply();
            then.run();
        });
    }

    private static Row choice(Main m, int res, String title, String[] names, int now, IntConsumer set) {
        Row r = new Row(m, res, title, names[now], null);
        return r.tap(() -> {
            Sheet s = m.sheet(title);
            for (int i = 0; i < names.length; i++) {
                int at = i;
                boolean on = names[i].contentEquals(r.sub.getText());
                Row x = new Row(m, R.drawable.ic_check, names[i], null, null);
                x.icon.setImageTintList(android.content.res.ColorStateList.valueOf(accent));
                x.icon.setVisibility(on ? View.VISIBLE : View.INVISIBLE);
                s.body.addView(x.tap(s.then(() -> { r.sub.setText(names[at]); set.accept(at); })));
            }
        });
    }

    private static void live(Main m) { for (Tab t : m.tabs) if (t.web != null) Web.apply(m, t, t.web); }

    static void settings(Main m) {
        LinearLayout p = m.panel("Settings", null);
        LinearLayout l = scroll(m, p);
        android.content.SharedPreferences sp = m.store.prefs;
        l.addView(heading(m, "Look"));
        l.addView(choice(m, R.drawable.ic_moon, "Theme", new String[]{"Same as the phone", "Light", "Dark"}, sp.getInt("theme", 0), m::theme));
        l.addView(toggle(m, R.drawable.ic_layers, "Dark pages", "When the theme is dark, websites are dark too", "darkPages", () -> live(m)));
        int[] sizes = {90, 100, 115, 130, 150};
        int at = 1;
        for (int i = 0; i < sizes.length; i++) if (sizes[i] == sp.getInt("text", 100)) at = i;
        l.addView(choice(m, R.drawable.ic_text, "Text size on pages", new String[]{"Small", "Normal", "Large", "Larger", "Largest"}, at, i -> { sp.edit().putInt("text", sizes[i]).apply(); live(m); }));
        l.addView(heading(m, "Browsing"));
        l.addView(choice(m, R.drawable.ic_search, "Search with", new String[]{"Google", "DuckDuckGo"}, sp.getInt("engine", 0), i -> sp.edit().putInt("engine", i).apply()));
        l.addView(toggle(m, R.drawable.ic_history, "Search suggestions", "Sends what you type to the search engine", "suggest", () -> {}));
        l.addView(toggle(m, R.drawable.ic_shield, "Block ads and trackers", "Known ad addresses are blocked, which also saves memory and data", "ads", () -> Ads.start(m)));
        l.addView(toggle(m, R.drawable.ic_image, "Load pictures", "Turn off for the lightest pages", "pictures", () -> live(m)));
        l.addView(new Row(m, R.drawable.ic_globe, "Default browser", isDefault(m) ? "Atlas opens links from other apps" : "Open links from other apps in Atlas", null).tap(() -> makeDefault(m)));
        l.addView(heading(m, "Accounts"));
        l.addView(new Row(m, R.drawable.ic_download, "Bring your things from Google", "Bookmarks and saved logins", null).tap(() -> google(m)));
        l.addView(new Row(m, R.drawable.ic_key, "Saved logins", "Kept encrypted on this phone", null).tap(() -> logins(m)));
        l.addView(heading(m, "Privacy"));
        l.addView(new Row(m, R.drawable.ic_trash, "Clear browsing data", "History, cookies, stored files", null).tap(() -> clear(m)));
        l.addView(heading(m, "About"));
        String version = "";
        try { version = m.getPackageManager().getPackageInfo(m.getPackageName(), 0).versionName; } catch (android.content.pm.PackageManager.NameNotFoundException ignored) {}
        android.content.pm.PackageInfo engine = WebView.getCurrentWebViewPackage();
        l.addView(new Row(m, R.drawable.ic_info, "Atlas " + version, "Web engine " + (engine == null ? "missing" : engine.versionName)
                + "\nInterface font: MiSans Latin, © Xiaomi Inc., used unmodified under the MiSans font licence\nIcons: Lucide, ISC licence\nAd addresses: Peter Lowe's list, pgl.yoyo.org", null));
    }

    private static LinearLayout scroll(Main m, LinearLayout p) {
        ScrollView sc = new ScrollView(m);
        LinearLayout l = column(m);
        l.setPadding(0, 0, 0, dp(24));
        sc.addView(l);
        p.addView(sc, lp(W, 0, 1));
        return l;
    }

    private static void clear(Main m) {
        Sheet s = m.sheet("Clear browsing data");
        s.body.addView(new Row(m, R.drawable.ic_history, "History", "The list of pages you opened", null).tap(s.then(() -> { m.store.clearHistory(); m.store.clearIcons(); m.say("History cleared"); })));
        s.body.addView(new Row(m, R.drawable.ic_lock, "Cookies and site data", "Signs you out of every site", null).tap(s.then(() -> {
            CookieManager.getInstance().removeAllCookies(null);
            WebStorage.getInstance().deleteAllData();
            m.say("Signed out everywhere");
        })));
        s.body.addView(new Row(m, R.drawable.ic_image, "Stored files", "Pages load a little slower the next time", null).tap(s.then(() -> {
            WebView w = m.cur.web != null ? m.cur.web : new WebView(m);
            w.clearCache(true);
            if (w != m.cur.web) w.destroy();
            m.say("Stored files cleared");
        })));
    }

    static boolean isDefault(Main m) {
        RoleManager r = m.getSystemService(RoleManager.class);
        return r != null && r.isRoleAvailable(RoleManager.ROLE_BROWSER) && r.isRoleHeld(RoleManager.ROLE_BROWSER);
    }

    private static void makeDefault(Main m) {
        RoleManager r = m.getSystemService(RoleManager.class);
        try {
            if (r != null && r.isRoleAvailable(RoleManager.ROLE_BROWSER) && !r.isRoleHeld(RoleManager.ROLE_BROWSER)) m.startActivityForResult(r.createRequestRoleIntent(RoleManager.ROLE_BROWSER), Main.DEFAULT);
            else m.startActivity(new Intent(Settings.ACTION_MANAGE_DEFAULT_APPS_SETTINGS));
        } catch (ActivityNotFoundException e) { m.say("Open the phone's Settings, then Apps, then Default apps"); }
    }

    // ---- from Google

    private static void step(Main m, LinearLayout l, int n, String s) {
        LinearLayout r = new LinearLayout(m);
        r.setPadding(dp(20), dp(6), dp(20), dp(6));
        r.addView(text(m, n + ".", 15, 2, accent), lp(dp(24), H, 0));
        r.addView(text(m, s, 15, 0, ink), lp(0, H, 1));
        l.addView(r);
    }

    static void google(Main m) {
        LinearLayout l = scroll(m, m.panel("From Google", null));
        l.addView(heading(m, "Saved logins"));
        step(m, l, 1, "Open Chrome on this phone, then its menu, Settings, Google Password Manager.");
        step(m, l, 2, "Tap its settings, then Export passwords, and save the file on the phone.");
        step(m, l, 3, "Come back here and choose that file. Atlas encrypts the logins and can then delete the file.");
        l.addView(heading(m, "Bookmarks"));
        step(m, l, 1, "In Chrome, open takeout.google.com, pick only Chrome, and download the export.");
        step(m, l, 2, "Choose the downloaded .zip here. A bookmarks .html file from Chrome on a computer works too.");
        l.addView(action(m, "Choose the file", true, () -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*");
            try { m.startActivityForResult(i, Main.GOOGLE); } catch (ActivityNotFoundException e) { m.say("No app on this phone can pick a file"); }
        }), margins(lp(W, H, 0), 20, 20, 20, 8));
        AutofillManager a = m.getSystemService(AutofillManager.class);
        if (a != null && a.isAutofillSupported()) {
            l.addView(heading(m, "Without a file"));
            l.addView(new Row(m, R.drawable.ic_key, "Let the phone fill logins", a.isEnabled() ? "On. Google can offer its saved logins when you tap a sign-in box" : "Choose Google as the phone's autofill service", null).tap(() -> {
                try { m.startActivity(new Intent(Settings.ACTION_REQUEST_SET_AUTOFILL_SERVICE, Uri.parse("package:" + m.getPackageName()))); }
                catch (ActivityNotFoundException e) { m.say("Open the phone's Settings and search for Autofill"); }
            }));
        }
    }

    static void imported(Main m, Uri file) {
        m.say("Reading the file");
        Store.io.execute(() -> {
            Google g = null;
            try { g = Google.load(m, file); } catch (IOException | GeneralSecurityException | RuntimeException ignored) {}
            Google r = g;
            Store.ui.post(() -> {
                if (r == null || !r.understood) {
                    Sheet s = m.sheet("Nothing to bring over in this file");
                    note(m, s, "Atlas reads the password file Chrome exports, a bookmarks .html file, or Takeout's .zip with Chrome in it.");
                    m.buttons(s, "Close", s::close, "Choose another", s.then(() -> m.startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*"), Main.GOOGLE)));
                    return;
                }
                m.store.prefs.edit().putBoolean("welcomed", true).apply();
                List<String> got = new ArrayList<>();
                if (r.logins > 0 || r.hadPasswords) got.add(r.logins == 1 ? "1 login" : r.logins + " logins");
                if (r.marks > 0 || !r.hadPasswords) got.add(r.marks == 1 ? "1 new bookmark" : r.marks + " new bookmarks");
                Sheet s = m.sheet("Added " + String.join(" and ", got));
                if (!r.hadPasswords) { note(m, s, "They are in Library, under Bookmarks."); s.body.addView(action(m, "Done", true, s::close), margins(lp(W, H, 0), 20, 0, 20, 12)); return; }
                note(m, s, "The file you exported still holds your passwords as plain text, so anyone with the phone can read it. Delete it now.");
                m.buttons(s, "Keep it", s::close, "Delete the file", s.then(() -> {
                    boolean gone = false;
                    try { gone = DocumentsContract.deleteDocument(m.getContentResolver(), file); } catch (IOException | RuntimeException e) { android.util.Log.w("Atlas", "can't delete the imported file", e); }
                    m.say(gone ? "The file is deleted" : "Atlas isn't allowed to delete it. Please delete it in the Files app");
                }));
            });
        });
    }

    private static void note(Main m, Sheet s, String words) {
        TextView t = text(m, words, 15, 0, muted);
        t.setPadding(dp(20), 0, dp(20), dp(16));
        s.body.addView(t);
    }

    private static void logins(Main m) {
        LinearLayout p = m.panel("Saved logins", null);
        List<Vault.Login> all;
        try { all = new ArrayList<>(Vault.all(m)); }
        catch (GeneralSecurityException | IOException | RuntimeException e) {
            p.addView(empty(m, "The saved logins can't be opened on this phone any more. Bring them over from Google again."), lp(W, 0, 1));
            p.addView(action(m, "Start over", false, () -> { Vault.clear(m); m.closePanel(); }), margins(lp(W, H, 0), 20, 0, 20, 20));
            return;
        }
        if (all.isEmpty()) { p.addView(empty(m, "Nothing saved yet. Bring your logins over from Google, and Atlas offers them when you tap a sign-in box."), lp(W, 0, 1)); return; }
        ListView l = new ListView(m);
        l.setDivider(null);
        l.setAdapter(new BaseAdapter() {
            @Override public int getCount() { return all.size(); }
            @Override public Object getItem(int i) { return all.get(i); }
            @Override public long getItemId(int i) { return i; }
            @Override public View getView(int i, View old, ViewGroup g) {
                Vault.Login x = all.get(i);
                Row r = old != null ? (Row) old : new Row(m, R.drawable.ic_key, "", "", button(m, R.drawable.ic_close, "", () -> {}));
                oneLine(r.title).setText(x.host);
                oneLine(r.sub).setText(x.user.isEmpty() ? "No user name" : x.user);
                View del = r.getChildAt(2);
                del.setContentDescription("Delete the login for " + x.host);
                del.setOnClickListener(v -> {
                    Sheet s = m.sheet("Delete the login for " + x.host + "?");
                    m.buttons(s, "Keep", s::close, "Delete", s.then(() -> {
                        try { Vault.remove(m, x); all.remove(x); notifyDataSetChanged(); }
                        catch (GeneralSecurityException | IOException e) { m.say("It couldn't be deleted"); }
                    }));
                });
                return r;
            }
        });
        p.addView(l, lp(W, 0, 1));
    }
}
