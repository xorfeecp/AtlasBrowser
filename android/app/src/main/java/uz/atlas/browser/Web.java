package uz.atlas.browser;

import android.Manifest;
import android.app.DownloadManager;
import android.content.ActivityNotFoundException;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.net.Uri;
import android.net.http.SslError;
import android.os.Environment;
import android.os.Handler;
import android.os.Message;
import android.provider.MediaStore;
import android.text.format.Formatter;
import android.util.Base64;
import android.view.View;
import android.webkit.CookieManager;
import android.webkit.GeolocationPermissions;
import android.webkit.HttpAuthHandler;
import android.webkit.MimeTypeMap;
import android.webkit.PermissionRequest;
import android.webkit.RenderProcessGoneDetail;
import android.webkit.SslErrorHandler;
import android.webkit.URLUtil;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceError;
import android.webkit.WebResourceRequest;
import android.webkit.WebResourceResponse;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.EditText;
import java.io.IOException;
import java.io.OutputStream;
import java.net.URISyntaxException;
import java.net.URLDecoder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/** Makes the page view of a tab and answers what the web engine asks. */
final class Web {
    private static final String DESKTOP = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/%s Safari/537.36";

    static WebView make(Main m, Tab t) {
        WebView w = new WebView(m);
        WebSettings s = w.getSettings();
        s.setJavaScriptEnabled(true);
        s.setDomStorageEnabled(true);
        s.setSupportMultipleWindows(true);
        s.setBuiltInZoomControls(true);
        s.setDisplayZoomControls(false);
        s.setUseWideViewPort(true);
        s.setLoadWithOverviewMode(true);
        s.setAllowFileAccess(false);
        s.setAllowContentAccess(false);
        s.setMixedContentMode(WebSettings.MIXED_CONTENT_COMPATIBILITY_MODE);
        apply(m, t, w);
        // A page nobody is looking at is the first thing Android may take memory back from.
        w.setRendererPriorityPolicy(WebView.RENDERER_PRIORITY_IMPORTANT, true);
        w.setWebViewClient(new Client(m, t));
        w.setWebChromeClient(new Chrome(m, t));
        w.setDownloadListener((url, ua, disposition, mime, length) -> download(m, t, w, url, ua, disposition, mime, length));
        w.setOnLongClickListener(v -> held(m, w));
        w.setOnScrollChangeListener((v, x, y, ox, oy) -> { if (m.cur == t) m.scrolled(y - oy, y); });
        w.setFindListener((active, count, done) -> { if (m.cur == t && done) m.found(active, count); });
        return w;
    }

    /** Settings that can change while a page is open. */
    @SuppressWarnings("deprecation") // setForceDark is the one that works on Android 12, and for an app targeting 32 on later ones
    static void apply(Main m, Tab t, WebView w) {
        WebSettings s = w.getSettings();
        boolean darken = Ui.dark && m.store.prefs.getBoolean("darkPages", true);
        s.setForceDark(darken ? WebSettings.FORCE_DARK_ON : WebSettings.FORCE_DARK_OFF);
        w.setBackgroundColor(darken ? Ui.bg : Color.WHITE);
        s.setLoadsImagesAutomatically(m.store.prefs.getBoolean("pictures", true));
        s.setTextZoom(m.store.prefs.getInt("text", 100));
        if (!t.desktop) { s.setUserAgentString(null); return; }
        java.util.regex.Matcher v = java.util.regex.Pattern.compile("Chrome/([\\d.]+)").matcher(WebSettings.getDefaultUserAgent(m));
        s.setUserAgentString(String.format(DESKTOP, v.find() ? v.group(1) : "120.0.0.0"));
    }

    private static final class Client extends WebViewClient {
        final Main m;
        final Tab t;
        Client(Main m, Tab t) { this.m = m; this.t = t; }

        @Override public WebResourceResponse shouldInterceptRequest(WebView v, WebResourceRequest r) {
            if (r.isForMainFrame()) { t.host = Parse.host(r.getUrl().toString()); return null; }
            return Ads.blocks(r.getUrl().getHost(), t.host) ? Ads.empty() : null;
        }

        @Override public boolean shouldOverrideUrlLoading(WebView v, WebResourceRequest r) {
            String url = r.getUrl().toString(), scheme = String.valueOf(r.getUrl().getScheme());
            if (scheme.matches("(?i)https?|about|blob|data|javascript")) return false;
            if (r.isForMainFrame() && (r.hasGesture() || r.isRedirect())) openApp(m, v, url);
            return true;
        }

        @Override public void onPageStarted(WebView v, String url, Bitmap icon) {
            t.error = null;
            t.host = Parse.host(url);
            m.moved(t, url);
        }

        @Override public void onPageFinished(WebView v, String url) { m.moved(t, url); }

        @Override public void doUpdateVisitedHistory(WebView v, String url, boolean reload) {
            if (!reload && t.error == null && URLUtil.isNetworkUrl(url)) m.store.visit(url, url.equals(v.getUrl()) && v.getTitle() != null ? v.getTitle() : Parse.host(url));
            m.moved(t, url);
        }

        @Override public void onReceivedError(WebView v, WebResourceRequest r, WebResourceError e) {
            if (!r.isForMainFrame()) return;
            String url = r.getUrl().toString();
            int c = e.getErrorCode();
            if (t.guessedHttps && url.startsWith("https://") && (c == ERROR_CONNECT || c == ERROR_TIMEOUT || c == ERROR_FAILED_SSL_HANDSHAKE)) {
                t.guessedHttps = false;
                v.loadUrl("http" + url.substring(5));
                return;
            }
            boolean offline = !m.online();
            t.error = offline ? "You're offline" : c == ERROR_HOST_LOOKUP ? "This site can't be found" : "This page didn't open";
            t.errorText = offline ? "Check Wi-Fi or mobile data, then try again."
                    : c == ERROR_HOST_LOOKUP ? "Check the spelling of " + Parse.host(url) + "."
                    : c == ERROR_TIMEOUT ? Parse.host(url) + " took too long to answer." : Parse.host(url) + " didn't answer the way it should.";
            m.refresh(t);
        }

        @Override public void onReceivedSslError(WebView v, SslErrorHandler h, SslError e) {
            h.cancel();
            if (!e.getUrl().equals(v.getUrl()) && !Parse.host(e.getUrl()).equals(t.host)) return; // a part of the page, not the page
            t.error = "This connection isn't private";
            t.errorText = "The security certificate of " + Parse.host(e.getUrl()) + " can't be trusted, so Atlas didn't open the page. If the phone's date is wrong, correct it and try again.";
            m.refresh(t);
        }

        @Override public void onReceivedHttpAuthRequest(WebView v, HttpAuthHandler h, String host, String realm) {
            Sheet s = m.sheet("Sign in to " + host);
            EditText user = m.input(s, "User name", false), pass = m.input(s, "Password", true);
            boolean[] sent = {false};
            m.buttons(s, "Cancel", s::close, "Sign in", () -> { sent[0] = true; h.proceed(user.getText().toString(), pass.getText().toString()); s.close(); });
            s.onClose(() -> { if (!sent[0]) h.cancel(); });
        }

        @Override public boolean onRenderProcessGone(WebView v, RenderProcessGoneDetail d) {
            boolean shown = m.cur == t;
            t.drop();
            t.state = null; // it may be of an earlier page
            if (d.didCrash()) {
                t.error = "This page stopped working";
                t.errorText = "It may have been too heavy for the phone's memory.";
            }
            if (shown) Store.ui.post(() -> { if (t.error != null) m.refresh(t); else m.show(t); });
            return true;
        }
    }

    private static final class Chrome extends WebChromeClient {
        final Main m;
        final Tab t;
        Chrome(Main m, Tab t) { this.m = m; this.t = t; }

        @Override public void onProgressChanged(WebView v, int p) { if (m.cur == t) m.progress(p); }

        @Override public void onReceivedTitle(WebView v, String title) {
            if (t.error != null || title == null) return;
            t.title = title;
            if (v.getUrl() != null) m.store.retitle(v.getUrl(), title);
        }

        @Override public void onReceivedIcon(WebView v, Bitmap b) { if (v.getUrl() != null && b != null) m.store.putIcon(v.getUrl(), b); }

        @Override public Bitmap getDefaultVideoPoster() { return Bitmap.createBitmap(1, 1, Bitmap.Config.ARGB_8888); }

        @Override public boolean onCreateWindow(WebView v, boolean dialog, boolean gesture, Message result) {
            if (!gesture) return false; // a pop-up nobody asked for
            Tab n = new Tab("");
            n.opener = t;
            m.add(n);
            ((WebView.WebViewTransport) result.obj).setWebView(n.web);
            result.sendToTarget();
            return true;
        }

        @Override public void onCloseWindow(WebView v) { if (t.opener != null) m.close(t); }

        @Override public void onShowCustomView(View v, CustomViewCallback c) { m.fullscreen(v, c); }
        @Override public void onHideCustomView() { m.fullscreen(null, null); }

        @Override public boolean onShowFileChooser(WebView v, ValueCallback<Uri[]> done, FileChooserParams p) {
            return m.pickFiles(done, p);
        }

        @Override public void onPermissionRequest(PermissionRequest r) {
            List<String> need = new ArrayList<>(), words = new ArrayList<>();
            for (String x : r.getResources()) {
                if (x.equals(PermissionRequest.RESOURCE_VIDEO_CAPTURE)) { need.add(Manifest.permission.CAMERA); words.add("camera"); }
                if (x.equals(PermissionRequest.RESOURCE_AUDIO_CAPTURE)) { need.add(Manifest.permission.RECORD_AUDIO); words.add("microphone"); }
            }
            if (need.isEmpty()) { r.deny(); return; }
            m.allow(r.getOrigin().toString(), "use the " + String.join(" and ", words), need, ok -> {
                if (!ok) { r.deny(); return; }
                List<String> give = new ArrayList<>();
                for (String x : r.getResources())
                    if (x.equals(PermissionRequest.RESOURCE_VIDEO_CAPTURE) || x.equals(PermissionRequest.RESOURCE_AUDIO_CAPTURE)) give.add(x);
                r.grant(give.toArray(new String[0]));
            });
        }

        @Override public void onGeolocationPermissionsShowPrompt(String origin, GeolocationPermissions.Callback c) {
            List<String> need = new ArrayList<>();
            need.add(Manifest.permission.ACCESS_FINE_LOCATION);
            need.add(Manifest.permission.ACCESS_COARSE_LOCATION);
            m.allow(origin, "know your location", need, ok -> c.invoke(origin, ok, false));
        }
    }

    /** tel:, mailto:, intent: and other links that belong to an app. */
    private static void openApp(Main m, WebView v, String url) {
        try {
            Intent i = url.startsWith("intent:") ? Intent.parseUri(url, Intent.URI_INTENT_SCHEME) : new Intent(Intent.ACTION_VIEW, Uri.parse(url));
            String fallback = i.getStringExtra("browser_fallback_url");
            // The page wrote this intent, so it may only reach what an app offers to any browser, and hand over nothing of Atlas's.
            i.addCategory(Intent.CATEGORY_BROWSABLE);
            i.setComponent(null);
            i.setSelector(null);
            i.setClipData(null);
            i.setFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            try { m.startActivity(i); }
            catch (ActivityNotFoundException | SecurityException e) {
                if (fallback != null && URLUtil.isNetworkUrl(fallback)) v.loadUrl(fallback);
                else m.say("No app on this phone opens this link");
            }
        } catch (URISyntaxException e) { m.say("This link is broken"); }
    }

    /** Long press on a link or a picture. Anywhere else the engine selects text. */
    private static boolean held(Main m, WebView w) {
        int type = w.getHitTestResult().getType();
        if (type != WebView.HitTestResult.SRC_ANCHOR_TYPE && type != WebView.HitTestResult.IMAGE_TYPE && type != WebView.HitTestResult.SRC_IMAGE_ANCHOR_TYPE) return false;
        w.requestFocusNodeHref(new Handler(m.getMainLooper(), msg -> {
            String link = msg.getData().getString("url"), src = msg.getData().getString("src");
            boolean web = link != null && URLUtil.isNetworkUrl(link);
            if (!web && src == null) return true;
            Sheet s = m.sheet(null);
            if (web) {
                android.widget.TextView at = Ui.oneLine(Ui.text(m, link, 13, 0, Ui.muted));
                at.setPadding(Ui.dp(20), 0, Ui.dp(20), Ui.dp(8));
                s.body.addView(at);
                s.body.addView(new Ui.Row(m, R.drawable.ic_add, "Open in new tab", null, null).tap(s.then(() -> m.open(link, true))));
                s.body.addView(new Ui.Row(m, R.drawable.ic_copy, "Copy link", null, null).tap(s.then(() -> m.copy(link))));
                s.body.addView(new Ui.Row(m, R.drawable.ic_share, "Share link", null, null).tap(s.then(() -> m.share(link))));
            }
            if (src != null) s.body.addView(new Ui.Row(m, R.drawable.ic_image, "Download picture", null, null).tap(s.then(() ->
                    save(m, m.cur, w, src, w.getSettings().getUserAgentString(), name(src, null, null), null))));
            return true;
        }).obtainMessage());
        return true;
    }

    // ---- downloads

    private static String name(String url, String disposition, String mime) {
        String n = Parse.fileName(disposition);
        if (n != null) return n;
        if (url.startsWith("blob:") || url.startsWith("data:")) {
            String ext = MimeTypeMap.getSingleton().getExtensionFromMimeType(mime);
            return "Atlas-" + new java.text.SimpleDateFormat("yyyyMMdd-HHmmss", java.util.Locale.ROOT).format(new java.util.Date()) + (ext == null ? "" : "." + ext);
        }
        return URLUtil.guessFileName(url, disposition, mime);
    }

    private static void download(Main m, Tab t, WebView w, String url, String ua, String disposition, String mime, long length) {
        android.util.Log.i("Atlas", "download offered: " + url.split(":", 2)[0] + " " + mime + " " + length);
        if (url.startsWith("data:")) mime = url.substring(5).split("[;,]", 2)[0];
        String name = name(url, disposition, mime), type = mime;
        Sheet s = m.sheet("Download this file?");
        android.widget.TextView what = Ui.text(m, name + (length > 0 ? "  ·  " + Formatter.formatShortFileSize(m, length) : ""), 15, 0, Ui.muted);
        what.setPadding(Ui.dp(20), 0, Ui.dp(20), Ui.dp(16));
        s.body.addView(what);
        m.buttons(s, "Cancel", s::close, "Download", s.then(() -> save(m, t, w, url, ua, name, type)));
        if (w.getUrl() == null && t.opener != null) s.onClose(() -> Store.ui.postDelayed(() -> m.close(t), 400)); // the tab was opened only for the file
    }

    private static void save(Main m, Tab t, WebView w, String url, String ua, String name, String mime) {
        if (url.startsWith("blob:")) {
            // The bytes live in the page. A synchronous read hands them back as this call's result, so no page gets a door into the app.
            String js = "(function(){try{var x=new XMLHttpRequest();x.open('GET'," + org.json.JSONObject.quote(url) + ",false);"
                    + "x.overrideMimeType('text/plain; charset=x-user-defined');x.send();var s=x.responseText,o='';"
                    + "for(var i=0;i<s.length;i+=8190){var p='';for(var j=i;j<i+8190&&j<s.length;j++)p+=String.fromCharCode(s.charCodeAt(j)&255);o+=btoa(p)}return o}catch(e){return ''}})()";
            w.evaluateJavascript(js, r -> {
                if (r == null || r.length() < 3) { m.say("The page took the file back before it could be saved"); return; }
                bytes(m, Base64.decode(r.substring(1, r.length() - 1), Base64.DEFAULT), name, mime);
            });
        } else if (url.startsWith("data:")) {
            int comma = url.indexOf(',');
            try {
                String body = url.substring(comma + 1);
                bytes(m, url.substring(0, comma).endsWith(";base64") ? Base64.decode(Uri.decode(body), Base64.DEFAULT)
                        : URLDecoder.decode(body.replace("+", "%2B"), "UTF-8").getBytes(StandardCharsets.UTF_8), name, mime);
            } catch (IOException | RuntimeException e) { m.say("This file is broken"); }
        } else {
            DownloadManager.Request r;
            try { r = new DownloadManager.Request(Uri.parse(url)); } catch (IllegalArgumentException e) { m.say("Atlas can't download this"); return; }
            String cookies = CookieManager.getInstance().getCookie(url);
            if (cookies != null) r.addRequestHeader("Cookie", cookies);
            r.addRequestHeader("User-Agent", ua);
            if (t.url != null && Parse.host(t.url).equals(Parse.host(url))) r.addRequestHeader("Referer", t.url);
            if (mime != null) r.setMimeType(mime);
            r.setTitle(name);
            r.setDestinationInExternalPublicDir(Environment.DIRECTORY_DOWNLOADS, name);
            r.setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED);
            long id = ((DownloadManager) m.getSystemService(Context.DOWNLOAD_SERVICE)).enqueue(r);
            m.store.addDownload(id, name, mime, null);
            m.say("Downloading " + name);
        }
    }

    private static void bytes(Main m, byte[] data, String name, String mime) {
        Store.io.execute(() -> {
            ContentResolver r = m.getContentResolver();
            ContentValues v = new ContentValues();
            v.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
            if (mime != null && mime.contains("/")) v.put(MediaStore.MediaColumns.MIME_TYPE, mime);
            Uri at = r.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, v);
            try (OutputStream o = r.openOutputStream(at)) { o.write(data); }
            catch (IOException | RuntimeException e) { Store.ui.post(() -> m.say("The file couldn't be saved")); return; }
            m.store.addDownload(0, name, mime, at.toString());
            Store.ui.post(() -> m.say("Saved " + name));
        });
    }
}
