package uz.atlas.browser;

import android.content.Context;
import java.io.ByteArrayInputStream;
import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Set;
import android.webkit.WebResourceResponse;

/** Blocks requests to known ad and tracker hosts. The same built-in hosts and Peter Lowe's list as Atlas for Windows. */
final class Ads {
    private static final String[] CORE = {"doubleclick.net", "googlesyndication.com", "googleadservices.com", "google-analytics.com",
            "googletagmanager.com", "googletagservices.com", "adservice.google.com", "connect.facebook.net", "pixel.facebook.com",
            "an.facebook.com", "amazon-adsystem.com", "taboola.com", "outbrain.com", "adnxs.com", "criteo.com", "criteo.net",
            "scorecardresearch.com", "quantserve.com", "hotjar.com", "moatads.com", "adsrvr.org", "rubiconproject.com",
            "pubmatic.com", "openx.net", "mc.yandex.ru", "an.yandex.ru"};
    private static final String LIST = "https://pgl.yoyo.org/adservers/serverlist.php?hostformat=nohtml&showintro=0&mimetype=plaintext";
    static volatile boolean on;
    private static volatile long[] hosts = pack(new HashSet<>(Arrays.asList(CORE)));

    static int size() { return hosts.length; }

    static void start(Context c) {
        on = Store.get(c).prefs.getBoolean("ads", true);
        File f = new File(c.getFilesDir(), "adhosts");
        Store.net.execute(() -> {
            if (f.exists()) try (DataInputStream in = new DataInputStream(new java.io.BufferedInputStream(new FileInputStream(f)))) {
                long[] h = new long[(int) (f.length() / 8)];
                for (int i = 0; i < h.length; i++) h[i] = in.readLong();
                if (h.length >= CORE.length) hosts = h;
            } catch (IOException ignored) {}
            if (!on || f.lastModified() > System.currentTimeMillis() - 7 * 86400000L) return;
            byte[] raw = Store.download(LIST, 1_000_000);
            if (raw == null) return;
            Set<String> all = new HashSet<>(Arrays.asList(CORE));
            for (String s : new String(raw, StandardCharsets.US_ASCII).split("\\s+")) if (s.matches("[a-z0-9.-]+\\.[a-z0-9-]+")) all.add(s);
            if (all.size() < 1000) return; // an error page, not the list
            hosts = pack(all);
            try (DataOutputStream out = new DataOutputStream(new java.io.BufferedOutputStream(new FileOutputStream(f)))) {
                for (long h : hosts) out.writeLong(h);
            } catch (IOException e) { f.delete(); }
        });
    }

    private static long[] pack(Set<String> names) {
        long[] h = new long[names.size()];
        int i = 0;
        for (String s : names) h[i++] = Parse.hash(s, 0);
        Arrays.sort(h);
        return h;
    }

    /** Runs off the main thread for every request a page makes. */
    static boolean blocks(String host, String page) {
        if (!on || host == null || Parse.related(host, page)) return false;
        long[] list = hosts;
        for (int i = 0; i >= 0 && host.indexOf('.', i) > 0; i = host.indexOf('.', i) + 1)
            if (Arrays.binarySearch(list, Parse.hash(host, i)) >= 0) return true;
        return false;
    }

    static WebResourceResponse empty() {
        return new WebResourceResponse("text/plain", "utf-8", new ByteArrayInputStream(new byte[0]));
    }
}
