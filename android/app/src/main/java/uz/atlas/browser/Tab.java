package uz.atlas.browser;

import android.os.Bundle;
import android.os.Parcel;
import android.webkit.WebView;

/** A tab is an address, a title and a small saved state. Only the tabs in use also hold a live page. */
final class Tab {
    String url;            // null: the home screen
    String title = "";
    byte[] state;          // back and forward list with scroll positions, once the page has been put to sleep
    WebView web;           // null while asleep
    Tab opener;            // the tab whose link opened this one
    boolean external;      // opened by another app: Back returns there
    boolean guessedHttps;  // "https://" was added by Atlas, not typed
    boolean desktop;
    long used;
    String error, errorText;
    volatile String host = ""; // read by the ad blocker off the main thread

    Tab(String url) { this.url = url; }

    String name() { return url == null ? "Home" : title == null || title.isEmpty() ? Parse.host(url) : title; }

    void keepState() {
        if (web == null) return;
        Bundle b = new Bundle();
        state = null;
        if (web.saveState(b) == null) return;
        Parcel p = Parcel.obtain();
        p.writeBundle(b);
        state = p.marshall();
        p.recycle();
    }

    boolean restore() {
        if (state == null) return false;
        Parcel p = Parcel.obtain();
        try {
            p.unmarshall(state, 0, state.length);
            p.setDataPosition(0);
            Bundle b = p.readBundle(getClass().getClassLoader());
            return b != null && web.restoreState(b) != null;
        } catch (RuntimeException e) { return false; } // written by another Android version
        finally { p.recycle(); }
    }

    void sleep() {
        if (web == null) return;
        keepState();
        drop();
    }

    void drop() {
        WebView w = web;
        web = null;
        if (w == null) return;
        if (w.getParent() != null) ((android.view.ViewGroup) w.getParent()).removeView(w);
        w.destroy();
    }
}
