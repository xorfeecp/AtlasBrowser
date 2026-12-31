package uz.atlas.browser;

import android.content.Context;
import android.net.Uri;
import java.io.BufferedInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/** Reads what Google and Chrome export: a bookmarks page, a password file, or Takeout's zip with the page inside. */
final class Google {
    int marks, logins;
    boolean understood, hadPasswords;

    static Google load(Context c, Uri file) throws IOException, GeneralSecurityException {
        Google g = new Google();
        try (InputStream raw = c.getContentResolver().openInputStream(file); BufferedInputStream in = new BufferedInputStream(raw)) {
            in.mark(4);
            boolean zip = in.read() == 'P' && in.read() == 'K';
            in.reset();
            if (!zip) g.take(c, in);
            else try (ZipInputStream z = new ZipInputStream(in)) {
                for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                    String n = e.getName().toLowerCase(Locale.ROOT);
                    if (n.endsWith(".csv") || n.endsWith(".html") && (n.contains("bookmark") || n.contains("chrome"))) g.take(c, z);
                }
            }
        }
        return g;
    }

    private void take(Context c, InputStream in) throws IOException, GeneralSecurityException {
        String s = new String(Store.read(in, 20_000_000), StandardCharsets.UTF_8);
        if (s.regionMatches(true, 0, "<!DOCTYPE NETSCAPE-Bookmark", 0, 27)) {
            marks += Store.get(c).addMarks(Parse.bookmarks(s));
            understood = true;
            return;
        }
        List<List<String>> rows = Parse.csv(s);
        if (!Vault.isLoginFile(rows)) return;
        logins += Vault.add(c, rows);
        understood = hadPasswords = true;
    }
}
