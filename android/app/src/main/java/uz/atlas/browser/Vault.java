package uz.atlas.browser;

import android.content.Context;
import android.security.keystore.KeyGenParameterSpec;
import android.security.keystore.KeyProperties;
import android.util.AtomicFile;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.security.GeneralSecurityException;
import java.security.KeyStore;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import javax.crypto.Cipher;
import javax.crypto.KeyGenerator;
import javax.crypto.SecretKey;
import javax.crypto.spec.GCMParameterSpec;
import org.json.JSONArray;
import org.json.JSONException;

/** Saved logins, encrypted with a key that Android's keystore holds and never hands out. */
final class Vault {
    static final class Login {
        final String host, user, pass;
        Login(String host, String user, String pass) { this.host = host; this.user = user; this.pass = pass; }
    }

    private static List<Login> cache;

    private static AtomicFile file(Context c) { return new AtomicFile(new File(c.getFilesDir(), "logins")); }

    private static SecretKey key() throws GeneralSecurityException, IOException {
        KeyStore ks = KeyStore.getInstance("AndroidKeyStore");
        ks.load(null);
        SecretKey k = (SecretKey) ks.getKey("logins", null);
        if (k != null) return k;
        KeyGenerator g = KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore");
        g.init(new KeyGenParameterSpec.Builder("logins", KeyProperties.PURPOSE_ENCRYPT | KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM).setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE).setKeySize(256).build());
        return g.generateKey();
    }

    static synchronized List<Login> all(Context c) throws GeneralSecurityException, IOException {
        if (cache != null) return cache;
        List<Login> out = new ArrayList<>();
        AtomicFile f = file(c);
        if (f.getBaseFile().exists()) {
            byte[] d = f.readFully();
            Cipher x = Cipher.getInstance("AES/GCM/NoPadding");
            x.init(Cipher.DECRYPT_MODE, key(), new GCMParameterSpec(128, d, 0, 12));
            try {
                JSONArray a = new JSONArray(new String(x.doFinal(d, 12, d.length - 12), StandardCharsets.UTF_8));
                for (int i = 0; i + 2 < a.length(); i += 3) out.add(new Login(a.getString(i), a.getString(i + 1), a.getString(i + 2)));
            } catch (JSONException e) { throw new IOException(e); }
        }
        return cache = out;
    }

    private static void save(Context c, List<Login> list) throws GeneralSecurityException, IOException {
        JSONArray a = new JSONArray();
        for (Login l : list) a.put(l.host).put(l.user).put(l.pass);
        Cipher x = Cipher.getInstance("AES/GCM/NoPadding");
        x.init(Cipher.ENCRYPT_MODE, key());
        byte[] body = x.doFinal(a.toString().getBytes(StandardCharsets.UTF_8));
        AtomicFile f = file(c);
        FileOutputStream out = f.startWrite();
        try { out.write(x.getIV()); out.write(body); f.finishWrite(out); } catch (IOException e) { f.failWrite(out); throw e; }
        cache = list;
    }

    /** Adds the logins in Google's password file; a newer password for the same site and name replaces the old one. */
    static synchronized int add(Context c, List<List<String>> rows) throws GeneralSecurityException, IOException {
        List<String> head = rows.get(0);
        int u = head.indexOf("url"), n = head.indexOf("username"), p = head.indexOf("password");
        List<Login> list = new ArrayList<>(all(c));
        int added = 0;
        for (List<String> r : rows.subList(1, rows.size())) {
            if (r.size() <= Math.max(u, Math.max(n, p)) || r.get(p).isEmpty()) continue;
            String host = r.get(u).startsWith("https://") || r.get(u).startsWith("http://") ? Parse.host(r.get(u)) : "";
            if (host.isEmpty()) continue; // saved for an Android app, not a website
            list.removeIf(l -> l.host.equals(host) && l.user.equals(r.get(n)));
            list.add(new Login(host, r.get(n), r.get(p)));
            added++;
        }
        list.sort((a, b) -> a.host.compareTo(b.host));
        save(c, list);
        return added;
    }

    static synchronized void remove(Context c, Login l) throws GeneralSecurityException, IOException {
        List<Login> list = new ArrayList<>(all(c));
        list.remove(l);
        save(c, list);
    }

    static synchronized void clear(Context c) { file(c).delete(); cache = null; }

    static synchronized void forget() { cache = null; }

    /** Logins for a page. Only over https, so a password never goes to a page someone on the network could have changed. */
    static List<Login> forPage(Context c, String url) {
        List<Login> out = new ArrayList<>();
        if (url == null || !url.startsWith("https://")) return out;
        try { for (Login l : all(c)) if (Parse.related(Parse.host(url), l.host)) out.add(l); }
        catch (GeneralSecurityException | IOException | RuntimeException e) { return out; }
        return out;
    }

    static boolean isLoginFile(List<List<String>> rows) {
        return !rows.isEmpty() && rows.get(0).containsAll(Arrays.asList("url", "username", "password"));
    }
}
