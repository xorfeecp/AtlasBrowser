package uz.atlas.browser;

import java.io.UnsupportedEncodingException;
import java.net.URLDecoder;
import java.net.URLEncoder;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Text handling with no Android classes in it, so ParseTest runs on a plain JVM. */
final class Parse {
    private static final Pattern HOST = Pattern.compile(
            "(localhost|\\d{1,3}(\\.\\d{1,3}){3}|([\\p{L}\\d_-]+\\.)+[\\p{L}][\\p{L}\\d-]+)(:\\d{1,5})?([/?#].*)?", Pattern.CASE_INSENSITIVE);

    /** What was typed in the address bar: a web address, or null when it is something to search for. */
    static String address(String typed) {
        String s = typed.trim();
        if (s.isEmpty() || s.matches("(?s).*\\s.*")) return null;
        if (s.matches("(?i)https?://.+")) return s;
        Matcher m = HOST.matcher(s);
        if (!m.matches()) return null;
        boolean local = m.group(1).equalsIgnoreCase("localhost") || m.group(2) != null;
        return (local ? "http://" : "https://") + s;
    }

    static String encode(String s) {
        try { return URLEncoder.encode(s, "UTF-8"); } catch (UnsupportedEncodingException e) { throw new AssertionError(e); }
    }

    /** Lower-case host without "www.", or "" when the address has none. */
    static String host(String url) {
        if (url == null) return "";
        int a = url.indexOf("://");
        if (a < 0) return "";
        a += 3;
        int b = a;
        while (b < url.length() && "/?#\\".indexOf(url.charAt(b)) < 0) b++;
        String h = url.substring(a, b);
        h = h.substring(h.lastIndexOf('@') + 1);
        if (h.startsWith("[")) return h.substring(0, h.indexOf(']') + 1);
        int port = h.indexOf(':');
        if (port >= 0) h = h.substring(0, port);
        h = h.toLowerCase(Locale.ROOT);
        return h.startsWith("www.") ? h.substring(4) : h;
    }

    static boolean under(String host, String parent) {
        return !parent.isEmpty() && (host.equals(parent) || host.endsWith("." + parent));
    }

    /** Same owner as far as two hosts can tell: one contains the other. Needs a dot, so "com" never matches. */
    static boolean related(String a, String b) {
        return a.contains(".") && b.contains(".") && (under(a, b) || under(b, a));
    }

    /** RFC 4180, as Google writes it: quotes doubled inside quotes, line breaks allowed inside them. */
    static List<List<String>> csv(String s) {
        List<List<String>> rows = new ArrayList<>();
        List<String> row = new ArrayList<>();
        StringBuilder cell = new StringBuilder();
        boolean quoted = false;
        for (int i = s.startsWith("\uFEFF") ? 1 : 0; i < s.length(); i++) {
            char c = s.charAt(i);
            if (quoted) {
                if (c != '"') cell.append(c);
                else if (i + 1 < s.length() && s.charAt(i + 1) == '"') { cell.append('"'); i++; }
                else quoted = false;
            } else if (c == '"') quoted = true;
            else if (c == ',') { row.add(cell.toString()); cell.setLength(0); }
            else if (c == '\n') { row.add(cell.toString()); cell.setLength(0); rows.add(row); row = new ArrayList<>(); }
            else if (c != '\r') cell.append(c);
        }
        if (cell.length() > 0 || !row.isEmpty()) { row.add(cell.toString()); rows.add(row); }
        return rows;
    }

    private static final Pattern MARK = Pattern.compile(
            "<H3[^>]*>(.*?)</H3>|<A\\s[^>]*?HREF=\"([^\"]*)\"[^>]*>(.*?)</A>|<DL[^>]*>|</DL>", Pattern.CASE_INSENSITIVE | Pattern.DOTALL);

    /** The bookmarks file every browser exports: {address, title, folder}. */
    static List<String[]> bookmarks(String html) {
        List<String[]> out = new ArrayList<>();
        ArrayDeque<String> folders = new ArrayDeque<>();
        String next = "";
        Matcher m = MARK.matcher(html);
        while (m.find()) {
            if (m.group(1) != null) next = text(m.group(1));
            else if (m.group(2) != null) {
                String url = text(m.group(2)), title = text(m.group(3));
                if (url.matches("(?i)https?://.+"))
                    out.add(new String[]{url, title.isEmpty() ? host(url) : title, folders.isEmpty() ? "" : folders.peek()});
            } else if (m.group().startsWith("</")) folders.poll();
            else { folders.push(next); next = ""; }
        }
        return out;
    }

    private static final Pattern ENTITY = Pattern.compile("&(#x?[0-9a-fA-F]+|amp|lt|gt|quot|apos|nbsp);");

    static String text(String html) {
        Matcher m = ENTITY.matcher(html.replaceAll("<[^>]*>", ""));
        StringBuffer out = new StringBuffer();
        while (m.find()) {
            String e = m.group(1), r;
            switch (e) {
                case "amp": r = "&"; break;
                case "lt": r = "<"; break;
                case "gt": r = ">"; break;
                case "quot": r = "\""; break;
                case "apos": r = "'"; break;
                case "nbsp": r = " "; break;
                default:
                    try {
                        r = new String(Character.toChars(e.startsWith("#x") ? Integer.parseInt(e.substring(2), 16) : Integer.parseInt(e.substring(1))));
                    } catch (IllegalArgumentException bad) { r = m.group(); }
            }
            m.appendReplacement(out, Matcher.quoteReplacement(r));
        }
        return m.appendTail(out).toString().trim();
    }

    private static final Pattern NAME_UTF8 = Pattern.compile("filename\\*\\s*=\\s*UTF-8''([^;]+)", Pattern.CASE_INSENSITIVE);

    /** The name a server gave in the modern form, which Android's own URLUtil ignores; null when there is none. */
    static String fileName(String disposition) {
        if (disposition == null) return null;
        Matcher m = NAME_UTF8.matcher(disposition);
        if (!m.find()) return null;
        try {
            String n = URLDecoder.decode(m.group(1).trim().replace("+", "%2B"), "UTF-8").replaceAll("[\\\\/:*?\"<>|\\p{Cntrl}]", "_");
            return n.isEmpty() || n.startsWith(".") ? null : n;
        } catch (IllegalArgumentException | UnsupportedEncodingException e) { return null; }
    }

    /** FNV-1a. Ad hosts are kept as sorted 64-bit numbers: 3,500 of them take 28 KB, as strings about 300 KB. */
    static long hash(String s, int from) {
        long h = 0xcbf29ce484222325L;
        for (int i = from; i < s.length(); i++) h = (h ^ s.charAt(i)) * 0x100000001b3L;
        return h;
    }
}
