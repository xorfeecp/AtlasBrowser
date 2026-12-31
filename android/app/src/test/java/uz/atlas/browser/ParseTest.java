package uz.atlas.browser;

import static org.junit.Assert.*;
import java.util.List;
import org.junit.Test;

public class ParseTest {
    @Test public void addressOrSearch() {
        assertEquals("https://example.com", Parse.address(" example.com "));
        assertEquals("https://kun.uz/uz/news?a=1", Parse.address("kun.uz/uz/news?a=1"));
        assertEquals("http://192.168.1.1", Parse.address("192.168.1.1"));
        assertEquals("http://localhost:8080/x", Parse.address("localhost:8080/x"));
        assertEquals("HTTPS://A.com", Parse.address("HTTPS://A.com"));
        for (String q : new String[]{"weather", "3.14", "what is node.js", "javascript:alert(1)", "file:///etc/hosts", "", "a.b c"})
            assertNull(q, Parse.address(q));
    }

    @Test public void hosts() {
        assertEquals("example.com", Parse.host("https://www.Example.com:8443/a?b#c"));
        assertEquals("evil.com", Parse.host("https://google.com@evil.com/"));
        assertEquals("evil.com", Parse.host("https://evil.com\\.google.com/"));
        assertEquals("", Parse.host("about:blank"));
        assertTrue(Parse.related("accounts.google.com", "google.com"));
        assertFalse(Parse.related("notgoogle.com", "google.com"));
        assertFalse(Parse.related("google.com", "com"));
    }

    @Test public void googlePasswordFile() {
        List<List<String>> r = Parse.csv("\uFEFFname,url,username,password,note\r\nx,https://a.com/,me,\"p,\"\"q\"\"\nz\",\r\n");
        assertEquals(2, r.size());
        assertEquals("name", r.get(0).get(0));
        assertEquals("p,\"q\"\nz", r.get(1).get(3));
        assertEquals(5, r.get(1).size());
    }

    @Test public void chromeBookmarksFile() {
        List<String[]> b = Parse.bookmarks("<!DOCTYPE NETSCAPE-Bookmark-file-1>\n<DL><p>\n<DT><H3 PERSONAL_TOOLBAR_FOLDER=\"true\">Bar</H3>\n<DL><p>\n"
                + "<DT><A HREF=\"https://a.com/?x=1&amp;y=2\" ADD_DATE=\"1\" ICON=\"data:image/png;base64,AA\">Tom &amp; Jerry&#39;s</A>\n"
                + "<DT><H3>Maths</H3>\n<DL><p><DT><A HREF=\"https://b.com\"></A></DL><p>\n<DT><A HREF=\"https://c.com\">C</A></DL><p>\n"
                + "<DT><A HREF=\"javascript:void(0)\">js</A></DL>");
        assertEquals(3, b.size());
        assertArrayEquals(new String[]{"https://a.com/?x=1&y=2", "Tom & Jerry's", "Bar"}, b.get(0));
        assertArrayEquals(new String[]{"https://b.com", "b.com", "Maths"}, b.get(1));
        assertEquals("Bar", b.get(2)[2]);
    }

    @Test public void downloadNames() {
        assertEquals("тест+1.pdf", Parse.fileName("attachment; filename=\"x.pdf\"; filename*=UTF-8''%D1%82%D0%B5%D1%81%D1%82+1.pdf"));
        assertEquals(".._x", Parse.fileName("attachment; filename*=UTF-8''..%2Fx") == null ? ".._x" : "leaked");
        assertNull(Parse.fileName("attachment; filename=x.pdf"));
    }

    @Test public void hashOfSuffix() {
        assertEquals(Parse.hash("ads.com", 0), Parse.hash("x.ads.com", 2));
    }
}
