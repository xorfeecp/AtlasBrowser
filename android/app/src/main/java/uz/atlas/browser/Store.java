package uz.atlas.browser;

import android.content.ContentValues;
import android.content.Context;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.database.sqlite.SQLiteDatabase;
import android.database.sqlite.SQLiteOpenHelper;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.os.Handler;
import android.os.Looper;
import android.util.LruCache;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.ThreadPoolExecutor;
import java.util.concurrent.TimeUnit;

/** Everything Atlas keeps on the phone, apart from saved logins (Vault) and what the web engine stores itself. */
final class Store extends SQLiteOpenHelper {
    static final Handler ui = new Handler(Looper.getMainLooper());
    static final ExecutorService io = pool(1), net = pool(2);
    private static Store instance;

    static final class Item {
        final String url, title, extra;
        Item(String url, String title, String extra) { this.url = url; this.title = title; this.extra = extra; }
    }

    private final Context app;
    final SharedPreferences prefs;
    private final LruCache<String, Bitmap> icons = new LruCache<>(48);
    private final Set<String> noIcon = new HashSet<>();

    static Store get(Context c) {
        if (instance == null) instance = new Store(c.getApplicationContext());
        return instance;
    }

    private static ExecutorService pool(int n) {
        ThreadPoolExecutor p = new ThreadPoolExecutor(n, n, 5, TimeUnit.SECONDS, new LinkedBlockingQueue<>());
        p.allowCoreThreadTimeOut(true);
        return p;
    }

    private Store(Context c) {
        super(c, "atlas.db", null, 1);
        app = c;
        prefs = c.getSharedPreferences("atlas", 0);
        setWriteAheadLoggingEnabled(true);
    }

    @Override public void onCreate(SQLiteDatabase d) {
        d.execSQL("CREATE TABLE history(url TEXT PRIMARY KEY, title TEXT, ts INTEGER, visits INTEGER)");
        d.execSQL("CREATE INDEX history_ts ON history(ts)");
        d.execSQL("CREATE TABLE marks(url TEXT PRIMARY KEY, title TEXT, folder TEXT, pos INTEGER)");
        d.execSQL("CREATE TABLE tabs(pos INTEGER PRIMARY KEY, url TEXT, title TEXT, state BLOB)");
        d.execSQL("CREATE TABLE downloads(id INTEGER PRIMARY KEY, job INTEGER, name TEXT, mime TEXT, uri TEXT)");
        String[][] first = {{"https://www.google.com/", "Google"}, {"https://m.youtube.com/", "YouTube"},
                {"https://www.wikipedia.org/", "Wikipedia"}, {"https://github.com/", "GitHub"}};
        for (int i = 0; i < first.length; i++)
            d.execSQL("INSERT INTO marks VALUES(?,?,'',?)", new Object[]{first[i][0], first[i][1], i});
    }

    @Override public void onUpgrade(SQLiteDatabase d, int from, int to) {}

    // ---- history and bookmarks

    void visit(String url, String title) {
        io.execute(() -> {
            SQLiteDatabase d = getWritableDatabase();
            long now = System.currentTimeMillis();
            d.execSQL("INSERT INTO history VALUES(?,?,?,1) ON CONFLICT(url) DO UPDATE SET title=excluded.title, ts=excluded.ts, visits=visits+1",
                    new Object[]{url, title, now});
            d.execSQL("DELETE FROM history WHERE ts<?", new Object[]{now - 90L * 86400000});
        });
    }

    void retitle(String url, String title) {
        io.execute(() -> getWritableDatabase().execSQL("UPDATE history SET title=? WHERE url=?", new Object[]{title, url}));
    }

    List<Item> history() { return items("SELECT url,title,ts FROM history ORDER BY ts DESC LIMIT 1000"); }
    List<Item> marks() { return items("SELECT url,title,folder FROM marks ORDER BY pos"); }

    /** The eight bookmarks used most, in the user's own order until there is any use to go by. */
    List<Item> tiles() {
        return items("SELECT m.url,m.title,m.folder FROM marks m LEFT JOIN history h ON h.url=m.url ORDER BY IFNULL(h.visits,0)>2 DESC, IFNULL(h.visits,0)*(IFNULL(h.visits,0)>2) DESC, m.pos LIMIT 8");
    }

    /** Best match first. Bookmarks count as five visits. */
    List<Item> match(String q) {
        String like = "%" + q.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_") + "%";
        return items("SELECT url,MAX(title),'' FROM (SELECT url,title,visits FROM history UNION ALL SELECT url,title,5 FROM marks)"
                + " WHERE url LIKE ? ESCAPE '\\' OR title LIKE ? ESCAPE '\\' GROUP BY url ORDER BY SUM(visits) DESC LIMIT 4", like, like);
    }

    private List<Item> items(String sql, String... args) {
        List<Item> out = new ArrayList<>();
        try (Cursor c = getReadableDatabase().rawQuery(sql, args)) {
            while (c.moveToNext()) out.add(new Item(c.getString(0), c.getString(1), c.getString(2)));
        }
        return out;
    }

    boolean marked(String url) {
        try (Cursor c = getReadableDatabase().rawQuery("SELECT 1 FROM marks WHERE url=?", new String[]{url})) { return c.moveToNext(); }
    }

    void mark(String url, String title) {
        getWritableDatabase().execSQL("INSERT OR IGNORE INTO marks SELECT ?,?,'',IFNULL(MAX(pos),0)+1 FROM marks", new Object[]{url, title});
    }

    void unmark(String url) { getWritableDatabase().delete("marks", "url=?", new String[]{url}); }
    void forget(String url) { getWritableDatabase().delete("history", "url=?", new String[]{url}); }
    void clearHistory() { getWritableDatabase().delete("history", null, null); }

    /** Adds bookmarks that aren't there yet and says how many were new. */
    int addMarks(List<String[]> list) {
        SQLiteDatabase d = getWritableDatabase();
        int added = 0, pos;
        d.beginTransaction();
        try {
            try (Cursor c = d.rawQuery("SELECT IFNULL(MAX(pos),0) FROM marks", null)) { c.moveToNext(); pos = c.getInt(0); }
            for (String[] m : list) {
                ContentValues v = new ContentValues();
                v.put("url", m[0]); v.put("title", m[1]); v.put("folder", m[2]); v.put("pos", ++pos);
                if (d.insertWithOnConflict("marks", null, v, SQLiteDatabase.CONFLICT_IGNORE) != -1) added++;
            }
            d.setTransactionSuccessful();
        } finally { d.endTransaction(); }
        return added;
    }

    // ---- open tabs

    void saveTabs(List<Object[]> rows, int current) {
        io.execute(() -> {
            SQLiteDatabase d = getWritableDatabase();
            d.beginTransaction();
            try {
                d.delete("tabs", null, null);
                for (int i = 0; i < rows.size(); i++) {
                    Object[] r = rows.get(i);
                    byte[] state = (byte[]) r[2];
                    // A row over 2 MB can't be read back, and a page that large reloads from its address just as well.
                    d.execSQL("INSERT INTO tabs VALUES(?,?,?,?)", new Object[]{i, r[0], r[1], state != null && state.length > 500_000 ? null : state});
                }
                d.setTransactionSuccessful();
            } finally { d.endTransaction(); }
        });
        prefs.edit().putInt("current", current).apply();
    }

    List<Object[]> loadTabs() {
        List<Object[]> out = new ArrayList<>();
        try (Cursor c = getReadableDatabase().rawQuery("SELECT url,title,state FROM tabs ORDER BY pos", null)) {
            while (c.moveToNext()) out.add(new Object[]{c.getString(0), c.getString(1), c.getBlob(2)});
        }
        return out;
    }

    // ---- downloads: "job" is Android's own download, "uri" a file Atlas wrote itself

    void addDownload(long job, String name, String mime, String uri) {
        ContentValues v = new ContentValues();
        v.put("job", job); v.put("name", name); v.put("mime", mime); v.put("uri", uri);
        getWritableDatabase().insert("downloads", null, v);
    }

    List<Object[]> downloads() {
        List<Object[]> out = new ArrayList<>();
        try (Cursor c = getReadableDatabase().rawQuery("SELECT id,job,name,mime,uri FROM downloads ORDER BY id DESC LIMIT 300", null)) {
            while (c.moveToNext()) out.add(new Object[]{c.getLong(0), c.getLong(1), c.getString(2), c.getString(3), c.getString(4)});
        }
        return out;
    }

    void removeDownload(long id) { getWritableDatabase().delete("downloads", "id=?", new String[]{"" + id}); }

    // ---- site icons: one small PNG per host in the cache folder

    private File iconFile(String host) {
        File dir = new File(app.getCacheDir(), "icons");
        dir.mkdirs();
        return new File(dir, Long.toHexString(Parse.hash(host, 0)));
    }

    Bitmap icon(String url) {
        String host = Parse.host(url);
        Bitmap b = icons.get(host);
        if (b == null && !host.isEmpty() && !noIcon.contains(host)) {
            b = BitmapFactory.decodeFile(iconFile(host).getPath());
            if (b != null) icons.put(host, b); else noIcon.add(host);
        }
        return b;
    }

    void putIcon(String url, Bitmap raw) {
        String host = Parse.host(url);
        if (host.isEmpty() || raw.getWidth() < 8) return;
        Bitmap have = icon(url);
        if (have != null && have.getWidth() >= Math.min(raw.getWidth(), 96)) return;
        Bitmap b = raw.getWidth() > 96 ? Bitmap.createScaledBitmap(raw, 96, 96 * raw.getHeight() / raw.getWidth(), true) : raw;
        icons.put(host, b);
        noIcon.remove(host);
        io.execute(() -> {
            try (FileOutputStream f = new FileOutputStream(iconFile(host))) { b.compress(Bitmap.CompressFormat.PNG, 100, f); }
            catch (IOException ignored) {}
        });
    }

    void trimIcons() { icons.evictAll(); }

    void clearIcons() {
        trimIcons();
        noIcon.clear();
        File[] all = new File(app.getCacheDir(), "icons").listFiles();
        if (all != null) for (File f : all) f.delete();
    }

    /** For a home tile whose site hasn't been opened yet. */
    void fetchIcon(String url, Runnable then) {
        String host = Parse.host(url), origin = url.replaceAll("^(https?://[^/?#]+).*", "$1");
        if (icon(url) != null || prefs.getLong("tried:" + host, 0) > System.currentTimeMillis() - 86400000L) return;
        net.execute(() -> {
            for (String path : new String[]{"/apple-touch-icon.png", "/favicon.ico"}) {
                byte[] d = download(origin + path, 300_000);
                Bitmap b = d == null ? null : BitmapFactory.decodeByteArray(d, 0, d.length);
                if (b != null && b.getWidth() >= 16) { ui.post(() -> { putIcon(url, b); then.run(); }); return; }
            }
            if (download(origin + "/", 1) != null) prefs.edit().putLong("tried:" + host, System.currentTimeMillis()).apply();
        });
    }

    /** Up to max bytes of a small file, or null when it can't be had. */
    static byte[] download(String url, int max) {
        try {
            HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
            c.setConnectTimeout(8000);
            c.setReadTimeout(8000);
            c.setRequestProperty("User-Agent", "Mozilla/5.0 (Linux; Android) Atlas");
            try (InputStream in = c.getInputStream()) { return read(in, max); } finally { c.disconnect(); }
        } catch (IOException | RuntimeException e) { return null; }
    }

    static byte[] read(InputStream in, int max) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        byte[] buf = new byte[16384];
        for (int n; out.size() < max && (n = in.read(buf, 0, Math.min(buf.length, max - out.size()))) > 0; ) out.write(buf, 0, n);
        return out.toByteArray();
    }
}
