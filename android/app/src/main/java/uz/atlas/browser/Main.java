package uz.atlas.browser;

import static uz.atlas.browser.Ui.*;

import android.app.Activity;
import android.app.ActivityManager;
import android.app.UiModeManager;
import android.content.ActivityNotFoundException;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.PackageManager;
import android.content.res.ColorStateList;
import android.content.res.Configuration;
import android.graphics.Bitmap;
import android.graphics.drawable.GradientDrawable;
import android.net.ConnectivityManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.GestureDetector;
import android.view.Gravity;
import android.view.HapticFeedbackConstants;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.webkit.URLUtil;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebView;
import android.widget.BaseAdapter;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;
import java.util.function.Consumer;
import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

public final class Main extends Activity {
    static final int FILES = 1, GOOGLE = 2, DEFAULT = 3;
    private static final int BAR = 60;

    Store store;
    final List<Tab> tabs = new ArrayList<>();
    Tab cur;
    private int live; // pages kept awake at once

    private FrameLayout root, page;
    private LinearLayout bar, findBar;
    private View progress, edit, custom;
    private TextView label, count, findCount, chip;
    private ImageView lead, reload;
    private EditText input, findInput;
    private boolean loading, keyboard;
    private Sheet sheet;
    final List<View> panels = new ArrayList<>();
    private WebChromeClient.CustomViewCallback customDone;
    private ValueCallback<Uri[]> picking;
    private Consumer<Boolean> asking;
    private final Set<String> allowed = new HashSet<>();

    // ---- life of the app

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        store = Store.get(this);
        ActivityManager.MemoryInfo mem = new ActivityManager.MemoryInfo();
        getSystemService(ActivityManager.class).getMemoryInfo(mem);
        live = mem.totalMem < 4_500_000_000L ? 2 : 4;
        Ads.start(this);
        build();
        for (Object[] r : store.loadTabs()) {
            Tab t = new Tab((String) r[0]);
            t.title = (String) r[1];
            t.state = (byte[]) r[2];
            tabs.add(t);
        }
        Tab start = tabs.isEmpty() ? null : tabs.get(Math.min(store.prefs.getInt("current", 0), tabs.size() - 1));
        if (b != null || !incoming(getIntent())) {
            if (start == null) add(new Tab(null)); else show(start);
        }
    }

    @Override protected void onNewIntent(Intent i) { super.onNewIntent(i); incoming(i); }

    /** A link or a search from another app. */
    private boolean incoming(Intent i) {
        String url = null;
        if (Intent.ACTION_VIEW.equals(i.getAction())) url = i.getDataString();
        else if (Intent.ACTION_WEB_SEARCH.equals(i.getAction())) url = resolve(String.valueOf(i.getStringExtra("query")));
        if (url == null || !URLUtil.isNetworkUrl(url)) return false;
        clearTop();
        tabs.removeIf(x -> x.url == null);
        if (!tabs.contains(cur)) cur = null;
        Tab t = new Tab(url);
        t.external = true;
        add(t);
        return true;
    }

    @Override protected void onStart() {
        super.onStart();
        if (cur == null) return;
        if (cur.web != null) { cur.web.onResume(); cur.web.resumeTimers(); } else if (cur.url != null) show(cur);
    }

    @Override protected void onStop() {
        super.onStop();
        save(true);
        android.webkit.CookieManager.getInstance().flush(); // sign-ins reach the disk now, whatever happens to Atlas next
        if (cur != null && cur.web != null) { cur.web.onPause(); cur.web.pauseTimers(); } // nothing runs while Atlas is out of sight
    }

    /** So that the open tabs survive even when Android closes Atlas without a warning. */
    private void saveSoon() {
        Store.ui.removeCallbacks(saver);
        Store.ui.postDelayed(saver, 5000);
    }

    private final Runnable saver = () -> save(false);

    /** withState also keeps each page's back list and place. Taking those stops the page for a moment, so only when it is out of sight. */
    private void save(boolean withState) {
        List<Object[]> rows = new ArrayList<>();
        int at = 0;
        for (Tab t : tabs) {
            if (t.url != null && t.url.isEmpty()) continue; // a pop-up that never got an address
            if (t == cur) at = rows.size();
            if (withState) t.keepState();
            rows.add(new Object[]{t.url, t.title, withState || t.web == null ? t.state : null}); // an awake page's last state is of an earlier place
        }
        store.saveTabs(rows, at);
    }

    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (level < TRIM_MEMORY_RUNNING_LOW) return;
        for (Tab t : tabs) if (t != cur) t.sleep();
        if (level >= TRIM_MEMORY_UI_HIDDEN) { store.trimIcons(); Vault.forget(); }
        // Android is about to close Atlas itself: give the page back first. Any earlier, and coming back to a heavy page would load it again.
        if (level >= TRIM_MEMORY_COMPLETE && cur != null && picking == null && custom == null) cur.sleep();
    }

    @Override protected void onDestroy() {
        Store.ui.removeCallbacks(saver);
        for (Tab t : tabs) t.drop();
        super.onDestroy();
    }

    @Override public void onConfigurationChanged(Configuration c) {
        super.onConfigurationChanged(c);
        if (night() != dark) rebuild(); else if (cur != null && cur.url == null) refresh(cur);
    }

    private boolean night() {
        int want = store.prefs.getInt("theme", 0);
        return want == 0 ? (getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES : want == 2;
    }

    /** 0 as the phone, 1 light, 2 dark */
    void theme(int t) {
        store.prefs.edit().putInt("theme", t).apply();
        if (Build.VERSION.SDK_INT >= 31) // so the start screen matches too
            getSystemService(UiModeManager.class).setApplicationNightMode(t == 0 ? UiModeManager.MODE_NIGHT_AUTO : t == 1 ? UiModeManager.MODE_NIGHT_NO : UiModeManager.MODE_NIGHT_YES);
        if (night() != dark) rebuild();
    }

    private void rebuild() {
        boolean settings = !panels.isEmpty();
        panels.clear();
        sheet = null;
        edit = null;
        page.removeAllViews();
        build();
        for (Tab t : tabs) if (t.web != null) Web.apply(this, t, t.web);
        show(cur);
        if (settings) Panels.settings(this);
    }

    // ---- the window

    private void build() {
        Ui.init(this, night());
        getWindow().setStatusBarColor(bg);
        getWindow().setNavigationBarColor(bg);
        getWindow().getDecorView().setBackgroundColor(bg);
        root = new FrameLayout(this);
        root.setBackgroundColor(bg);
        page = new FrameLayout(this);
        root.addView(page, fl(W, W, 0));
        root.addView(bar = bar(), fl(W, dp(BAR), Gravity.BOTTOM));
        progress = new View(this);
        progress.setBackgroundColor(accent);
        progress.setPivotX(0);
        progress.setAlpha(0);
        FrameLayout.LayoutParams p = fl(W, dp(2), Gravity.TOP);
        root.addView(progress, p);
        chip = action(this, "", true, this::fillLogin);
        chip.setCompoundDrawablePadding(dp(8));
        android.graphics.drawable.Drawable key = getDrawable(R.drawable.ic_key).mutate();
        key.setTint(onAccent);
        key.setBounds(0, 0, dp(18), dp(18));
        chip.setCompoundDrawables(key, null, null, null);
        chip.setElevation(dp(4));
        chip.setVisibility(View.GONE);
        FrameLayout.LayoutParams cp = fl(H, H, Gravity.BOTTOM | Gravity.CENTER_HORIZONTAL);
        cp.setMargins(dp(16), 0, dp(16), dp(12));
        root.addView(chip, cp);
        // On the window itself: by the time insets reach the views inside, Android has taken the keyboard out of them.
        getWindow().getDecorView().setOnApplyWindowInsetsListener((v, in) -> {
            keyboard(in.isVisible(WindowInsets.Type.ime()));
            return v.onApplyWindowInsets(in);
        });
        setContentView(root);
        WindowInsetsController c = getWindow().getInsetsController();
        int both = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
        if (c != null) c.setSystemBarsAppearance(dark ? 0 : both, both);
        frozen = keyboard = false;
        layoutPage();
    }

    private LinearLayout bar() {
        LinearLayout b = new LinearLayout(this);
        b.setGravity(Gravity.CENTER_VERTICAL);
        b.setPadding(dp(10), 0, dp(2), 0);
        b.setBackgroundColor(bg);
        Ui.block(b);
        LinearLayout pill = pill();
        lead = icon(this, R.drawable.ic_search, muted);
        pill.addView(lead, margins(lp(dp(18), dp(18), 0), 14, 0, 10, 0));
        label = oneLine(text(this, "", 16, 1, ink));
        pill.addView(label, lp(0, H, 1));
        reload = button(this, R.drawable.ic_refresh, "Reload", () -> {
            if (cur.web == null || cur.error != null) retry();
            else if (loading) cur.web.stopLoading();
            else cur.web.reload();
        });
        pill.addView(reload, lp(dp(44), dp(44), 0));
        pill.setContentDescription("Address bar");
        pill.setOnClickListener(v -> startEdit());
        pill.setOnLongClickListener(v -> { if (cur.url != null) copy(cur.url); return cur.url != null; });
        GestureDetector swipe = new GestureDetector(this, new GestureDetector.SimpleOnGestureListener() {
            @Override public boolean onDown(MotionEvent e) { return true; }
            @Override public boolean onFling(MotionEvent a, MotionEvent z, float vx, float vy) {
                if (Math.abs(vx) < Math.abs(vy) * 1.5f) { if (vy < -dp(300)) tabSheet(); return vy < 0; }
                int to = tabs.indexOf(cur) + (vx < 0 ? 1 : -1);
                if (to < 0 || to >= tabs.size()) return false;
                show(tabs.get(to));
                page.setTranslationX((vx < 0 ? 1 : -1) * dp(48));
                page.setAlpha(0.4f);
                page.animate().translationX(0).alpha(1).setDuration(200).setInterpolator(EASE);
                return true;
            }
        });
        pill.setOnTouchListener((v, e) -> {
            if (!swipe.onTouchEvent(e) || e.getActionMasked() != MotionEvent.ACTION_UP) return false;
            v.setPressed(false);
            MotionEvent stop = MotionEvent.obtain(e);
            stop.setAction(MotionEvent.ACTION_CANCEL); // it was a swipe, not a tap
            v.onTouchEvent(stop);
            stop.recycle();
            return true;
        });
        b.addView(pill, lp(0, dp(44), 1));
        FrameLayout tabsButton = new FrameLayout(this);
        count = text(this, "1", 12, 2, ink);
        count.setGravity(Gravity.CENTER);
        count.setLineSpacing(0, 1);
        GradientDrawable box = round(0, 6);
        box.setStroke(dp(1.75f), ink);
        count.setBackground(box);
        tabsButton.addView(count, fl(dp(22), dp(22), Gravity.CENTER));
        tabsButton.setBackground(press(null, 24));
        tabsButton.setOnClickListener(v -> tabSheet());
        tabsButton.setOnLongClickListener(v -> { newTab(); return true; });
        b.addView(tabsButton, lp(dp(48), dp(48), 0));
        b.addView(button(this, R.drawable.ic_more_vertical, "Menu", this::menu));
        return b;
    }

    private LinearLayout pill() {
        LinearLayout pill = new LinearLayout(this);
        pill.setGravity(Gravity.CENTER_VERTICAL);
        pill.setBackground(press(round(field, 22), 22));
        return pill;
    }

    /** The bar stays put while a page scrolls. Sliding it away changed the page's height each time, and a heavy page lays itself out anew for that. */
    private void layoutPage() {
        if (frozen) return;
        FrameLayout.LayoutParams p = (FrameLayout.LayoutParams) page.getLayoutParams();
        int m = keyboard && edit == null && findBar == null ? 0 : dp(BAR);
        if (p.bottomMargin == m && p.height == W) return;
        p.bottomMargin = m;
        p.height = W;
        page.setLayoutParams(p);
    }

    private boolean frozen;

    /** While an address is typed the page behind keeps its size, so the keyboard doesn't make it lay itself out twice. */
    private void freeze(boolean on) {
        frozen = on;
        if (on) { page.getLayoutParams().height = page.getHeight(); page.requestLayout(); } else layoutPage();
    }

    private void keyboard(boolean up) {
        if (keyboard == up) return;
        keyboard = up;
        bar.setVisibility(up && edit == null && findBar == null && sheet == null && panels.isEmpty() ? View.GONE : View.VISIBLE);
        if (!up && edit != null) endEdit();
        if (!up) freeze(false); else layoutPage();
        if (!up) chip.setVisibility(View.GONE); else offerLogin();
    }

    // ---- tabs

    void add(Tab t) {
        int at = tabs.indexOf(cur);
        tabs.add(t.opener != null || t.external ? at + 1 : tabs.size(), t);
        show(t);
    }

    /** A home screen that is already open serves as the new tab. */
    private void newTab() {
        for (Tab t : tabs) if (t.url == null) { show(t); return; }
        add(new Tab(null));
    }

    void open(String url, boolean newTab) {
        if (newTab) {
            Tab t = new Tab(url);
            t.opener = cur;
            add(t);
        } else go(url);
    }

    /** Loads an address in the tab that is showing. */
    void go(String url) {
        Tab t = cur;
        t.error = null;
        if (t.web == null) { t.url = url; t.state = null; show(t); }
        else t.web.loadUrl(url);
    }

    void show(Tab t) {
        if (cur != null && cur != t && cur.web != null) cur.web.onPause();
        cur = t;
        t.used = System.nanoTime();
        endFind();
        if (t.web == null && t.url != null) {
            t.error = null;
            t.web = Web.make(this, t);
            t.web.resumeTimers();
            if (!t.restore() && !t.url.isEmpty()) t.web.loadUrl(t.url);
        } else if (t.web != null) t.web.onResume();
        List<Tab> awake = new ArrayList<>(tabs);
        awake.removeIf(x -> x.web == null || x == t);
        awake.sort((a, b) -> Long.compare(b.used, a.used));
        for (int i = live - 1; i < awake.size(); i++) awake.get(i).sleep();
        Store.ui.removeCallbacks(tidy);
        if (!awake.isEmpty()) Store.ui.postDelayed(tidy, 20000);
        progress(t.web == null ? 100 : t.web.getProgress());
        refresh(t);
    }

    /**
     * All pages share one engine process, so a page left behind slows the one in front. With little memory it goes to sleep after a while,
     * unless the page in front was opened from it and may still talk to it, like a sign-in window.
     */
    private final Runnable tidy = () -> {
        if (live > 2 || cur == null) return;
        boolean slept = false;
        for (Tab t : tabs) if (t != cur && t != cur.opener && t.web != null) { t.sleep(); slept = true; }
        if (slept) getApplication().onTrimMemory(TRIM_MEMORY_RUNNING_CRITICAL); // or the engine keeps the page's memory until Android runs short
    };

    void close(Tab t) {
        int at = tabs.indexOf(t);
        if (at < 0) return;
        tabs.remove(at);
        Tab next = tabs.contains(t.opener) ? t.opener : tabs.isEmpty() ? null : tabs.get(Math.min(at, tabs.size() - 1));
        for (Tab x : tabs) if (x.opener == t) x.opener = null;
        t.drop();
        saveSoon();
        if (t == cur) { cur = null; if (next == null) add(new Tab(null)); else show(next); }
        else count();
    }

    /** Asks for the address again after an error. */
    void retry() {
        if (cur.web == null) { show(cur); return; }
        cur.error = null;
        cur.web.loadUrl(cur.url);
        refresh(cur);
    }

    /** The page went somewhere, by itself or because of a tap. */
    void moved(Tab t, String url) {
        if (url == null || url.equals("about:blank") && t.url != null && !t.url.isEmpty()) return;
        boolean same = t.error == null && t.url != null && Parse.host(url).equals(Parse.host(t.url)) && url.startsWith("https:") == t.url.startsWith("https:") && page.getChildCount() == 1 && page.getChildAt(0) == t.web;
        if (!url.equals(t.url)) saveSoon();
        t.url = url;
        if (t.web != null && t.web.getTitle() != null && t.error == null) t.title = t.web.getTitle();
        if (!same) refresh(t);
    }

    /** Puts the right thing on the screen for a tab: home, page or what went wrong. */
    void refresh(Tab t) {
        if (t != cur) return;
        View has = page.getChildAt(0);
        if (t.url == null || has == null || has != t.web) {
            page.removeAllViews();
            if (t.url == null) page.addView(Panels.home(this), fl(W, W, 0));
            else if (t.web != null) page.addView(t.web, fl(W, W, 0));
        } else if (page.getChildCount() > 1) page.removeViewAt(1);
        if (t.web != null) t.web.setVisibility(t.error == null ? View.VISIBLE : View.INVISIBLE); // the engine's own error page stays hidden
        if (t.url != null && t.error != null) page.addView(Panels.error(this, t), fl(W, W, 0));
        boolean home = t.url == null;
        boolean secure = !home && t.url.startsWith("https://") && t.error == null;
        label.setText(home || t.url.isEmpty() ? "Search or type an address" : Parse.host(t.url).isEmpty() ? t.url : Parse.host(t.url));
        label.setTextColor(home ? muted : ink);
        lead.setImageResource(home ? R.drawable.ic_search : secure ? R.drawable.ic_lock : R.drawable.ic_info);
        lead.setContentDescription(home ? null : secure ? "Secure connection" : "Not secure");
        reload.setVisibility(home ? View.GONE : View.VISIBLE);
        count();
    }

    private void count() {
        count.setText(tabs.size() > 99 ? "99" : "" + tabs.size());
        ((View) count.getParent()).setContentDescription("Tabs, " + tabs.size() + " open");
    }

    void progress(int p) {
        boolean now = p < 100;
        if (now != loading) {
            loading = now;
            reload.setImageResource(now ? R.drawable.ic_close : R.drawable.ic_refresh);
            reload.setContentDescription(now ? "Stop" : "Reload");
            progress.animate().alpha(now ? 1 : 0).setDuration(now ? 80 : 240);
            if (now) progress.setScaleX(0);
        }
        progress.animate().scaleX(p / 100f);
    }

    boolean online() { return getSystemService(ConnectivityManager.class).getActiveNetwork() != null; }

    // ---- address bar

    String resolve(String typed) {
        String url = Parse.address(typed);
        return url != null ? url : (store.prefs.getInt("engine", 0) == 1 ? "https://duckduckgo.com/?q=" : "https://www.google.com/search?q=") + Parse.encode(typed.trim());
    }

    private static final class Hint {
        final String text, url;
        final boolean search;
        Hint(String text, String url, boolean search) { this.text = text; this.url = url; this.search = search; }
    }

    private void startEdit() {
        if (edit != null) return;
        LinearLayout all = column(this);
        all.setBackgroundColor(bg);
        Ui.block(all);
        List<Hint> hints = new ArrayList<>();
        BaseAdapter adapter = new BaseAdapter() {
            @Override public int getCount() { return hints.size(); }
            @Override public Object getItem(int i) { return hints.get(i); }
            @Override public long getItemId(int i) { return i; }
            @Override public View getView(int i, View old, ViewGroup g) {
                Hint h = hints.get(hints.size() - 1 - i); // best match at the bottom, next to the keyboard
                Row r = old != null ? (Row) old : new Row(Main.this, 0, "", "", button(Main.this, R.drawable.ic_arrow_up_left, "Edit this", () -> {}));
                oneLine(r.title).setText(h.text);
                oneLine(r.sub).setText(h.search ? null : Parse.host(h.url));
                r.sub.setVisibility(h.search ? View.GONE : View.VISIBLE);
                if (h.search) { r.site(null); r.icon.setImageResource(R.drawable.ic_search); } else r.site(store.icon(h.url));
                r.getChildAt(2).setOnClickListener(v -> { input.setText(h.search ? h.text : h.url); input.setSelection(input.length()); });
                return r.tap(() -> leave(h.url, false));
            }
        };
        ListView list = new ListView(this);
        list.setAdapter(adapter);
        list.setDivider(null);
        list.setStackFromBottom(true);
        list.setTranscriptMode(ListView.TRANSCRIPT_MODE_ALWAYS_SCROLL);
        all.addView(list, lp(W, 0, 1));
        LinearLayout line = new LinearLayout(this);
        line.setGravity(Gravity.CENTER_VERTICAL);
        line.setPadding(dp(10), 0, dp(2), 0);
        LinearLayout pill = pill();
        input = new EditText(this);
        style(input, 16, 1, ink);
        input.setBackground(null);
        input.setHint("Search or type an address");
        input.setHintTextColor(muted);
        input.setSingleLine(true);
        input.setPadding(dp(16), 0, dp(4), 0);
        input.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        input.setImeOptions(EditorInfo.IME_ACTION_GO | EditorInfo.IME_FLAG_NO_FULLSCREEN | EditorInfo.IME_FLAG_NO_EXTRACT_UI);
        input.setSelectAllOnFocus(true);
        input.setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO);
        if (cur.url != null) input.setText(cur.url);
        pill.addView(input, lp(0, W, 1));
        ImageView clear = button(this, R.drawable.ic_close, "Clear", () -> input.setText(""));
        pill.addView(clear, lp(dp(44), dp(44), 0));
        clear.setVisibility(cur.url == null ? View.GONE : View.VISIBLE);
        line.addView(pill, lp(0, dp(44), 1));
        TextView cancel = text(this, "Cancel", 15, 1, accent);
        cancel.setGravity(Gravity.CENTER);
        cancel.setPadding(dp(14), 0, dp(14), 0);
        cancel.setBackground(press(null, 24));
        cancel.setOnClickListener(v -> endEdit());
        line.addView(cancel, lp(H, dp(48), 0));
        all.addView(line, lp(W, dp(BAR), 0));
        input.setOnEditorActionListener((v, a, e) -> {
            if (e != null && e.getAction() != KeyEvent.ACTION_DOWN) return true;
            String s = v.getText().toString();
            if (!s.trim().isEmpty()) leave(resolve(s), Parse.address(s) != null && !s.contains("://"));
            return true;
        });
        input.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) {}
            @Override public void onTextChanged(CharSequence s, int a, int b, int c) {}
            @Override public void afterTextChanged(Editable e) {
                clear.setVisibility(e.length() == 0 ? View.GONE : View.VISIBLE);
                suggest(e.toString().trim(), hints, adapter);
            }
        });
        edit = all;
        freeze(true);
        root.addView(all, fl(W, W, 0));
        all.setAlpha(0);
        all.animate().alpha(1).setDuration(120);
        input.requestFocus();
        input.post(() -> { if (input != null) getSystemService(InputMethodManager.class).showSoftInput(input, 0); });
        suggest("", hints, adapter);
    }

    private void suggest(String q, List<Hint> hints, BaseAdapter adapter) {
        View now = edit;
        Consumer<List<Hint>> put = found -> { hints.clear(); hints.addAll(found); adapter.notifyDataSetChanged(); };
        Store.io.execute(() -> {
            List<Hint> own = new ArrayList<>();
            if (!q.isEmpty() && Parse.address(q) == null) own.add(new Hint(q, resolve(q), true));
            for (Store.Item i : store.match(q)) own.add(new Hint(i.title == null || i.title.isEmpty() ? Parse.host(i.url) : i.title, i.url, false));
            Store.ui.post(() -> { if (current(q, now)) put.accept(own); });
            if (q.length() < 2 || Parse.address(q) != null || !store.prefs.getBoolean("suggest", true)) return;
            Store.ui.postDelayed(() -> {
                if (!current(q, now)) return; // still typing
                Store.net.execute(() -> {
                    boolean duck = store.prefs.getInt("engine", 0) == 1;
                    byte[] r = Store.download((duck ? "https://duckduckgo.com/ac/?type=list&q=" : "https://suggestqueries.google.com/complete/search?client=firefox&ie=utf-8&oe=utf-8&q=") + Parse.encode(q), 50_000);
                    if (r == null) return;
                    List<Hint> more = new ArrayList<>(own);
                    try {
                        JSONArray a = new JSONArray(new String(r, java.nio.charset.StandardCharsets.UTF_8)).getJSONArray(1);
                        for (int i = 0; i < a.length() && more.size() < 9; i++)
                            if (!a.getString(i).equalsIgnoreCase(q)) more.add(new Hint(a.getString(i), resolve(a.getString(i)), true));
                    } catch (JSONException e) { return; }
                    Store.ui.post(() -> { if (current(q, now)) put.accept(more); });
                });
            }, 140);
        });
    }

    private boolean current(String q, View from) {
        return edit != null && (from == null || from == edit) && input != null && (input.getText().toString().trim().equals(q) || q.isEmpty() && cur.url != null && input.getText().toString().equals(cur.url));
    }

    private void leave(String url, boolean guessed) {
        endEdit();
        cur.guessedHttps = guessed;
        go(url);
    }

    private void endEdit() {
        if (edit == null) return;
        View was = edit;
        edit = null;
        getSystemService(InputMethodManager.class).hideSoftInputFromWindow(root.getWindowToken(), 0);
        input = null;
        bar.setVisibility(View.VISIBLE);
        if (!keyboard) freeze(false);
        was.animate().alpha(0).setDuration(120).withEndAction(() -> root.removeView(was));
    }

    // ---- sheets

    Sheet sheet(String title) {
        if (sheet != null) sheet.close();
        Sheet s = new Sheet(this, root, title);
        sheet = s;
        s.addOnAttachStateChangeListener(new View.OnAttachStateChangeListener() {
            @Override public void onViewAttachedToWindow(View v) {}
            @Override public void onViewDetachedFromWindow(View v) { if (sheet == s) sheet = null; }
        });
        return s;
    }

    void buttons(Sheet s, String no, Runnable onNo, String yes, Runnable onYes) {
        LinearLayout l = new LinearLayout(this);
        l.addView(action(this, no, false, onNo), margins(lp(0, H, 1), 20, 8, 6, 12));
        l.addView(action(this, yes, true, onYes), margins(lp(0, H, 1), 6, 8, 20, 12));
        s.body.addView(l);
    }

    EditText input(Sheet s, String hint, boolean secret) {
        EditText e = new EditText(this);
        style(e, 16, 0, ink);
        e.setHint(hint);
        e.setHintTextColor(muted);
        e.setSingleLine(true);
        e.setInputType(InputType.TYPE_CLASS_TEXT | (secret ? InputType.TYPE_TEXT_VARIATION_PASSWORD : InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS));
        e.setBackground(round(field, 14));
        e.setPadding(dp(16), dp(13), dp(16), dp(13));
        s.body.addView(e, margins(lp(W, H, 0), 20, 0, 20, 10));
        return e;
    }

    private void menu() {
        Sheet s = sheet(null);
        boolean web = cur.url != null && cur.web != null;
        LinearLayout top = new LinearLayout(this);
        top.setPadding(dp(12), 0, dp(12), dp(8));
        boolean marked = cur.url != null && store.marked(cur.url);
        Object[][] five = {
                {R.drawable.ic_back, "Back", cur.url != null, (Runnable) this::back},
                {R.drawable.ic_forward, "Forward", web && cur.web.canGoForward(), (Runnable) () -> cur.web.goForward()},
                {R.drawable.ic_home, "Home", cur.url != null, (Runnable) this::home},
                {marked ? R.drawable.ic_star_on : R.drawable.ic_star, marked ? "Remove bookmark" : "Add bookmark", cur.url != null && !cur.url.isEmpty(), (Runnable) () -> {
                    if (marked) store.unmark(cur.url); else store.mark(cur.url, cur.name());
                    say(marked ? "Bookmark removed" : "Bookmark added");
                }},
                {R.drawable.ic_share, "Share", cur.url != null, (Runnable) () -> share(cur.url)}};
        for (Object[] x : five) {
            ImageView v = button(this, (int) x[0], (String) x[1], s.then((Runnable) x[3]));
            v.setEnabled((boolean) x[2]);
            v.setAlpha((boolean) x[2] ? 1 : 0.35f);
            if (x[0].equals(R.drawable.ic_star_on)) v.setImageTintList(ColorStateList.valueOf(accent));
            top.addView(v, lp(0, dp(52), 1));
        }
        s.body.addView(top);
        View rule = new View(this);
        rule.setBackgroundColor(line);
        s.body.addView(rule, lp(W, 1, 0));
        LinearLayout rows = column(this);
        rows.addView(new Row(this, R.drawable.ic_add, "New tab", null, null).tap(s.then(this::newTab)));
        rows.addView(new Row(this, R.drawable.ic_bookmark, "Bookmarks", null, null).tap(s.then(() -> Panels.library(this, 0))));
        rows.addView(new Row(this, R.drawable.ic_history, "History", null, null).tap(s.then(() -> Panels.library(this, 1))));
        rows.addView(new Row(this, R.drawable.ic_download, "Downloads", null, null).tap(s.then(() -> Panels.library(this, 2))));
        if (web) {
            rows.addView(new Row(this, R.drawable.ic_search, "Find in page", null, null).tap(s.then(this::startFind)));
            rows.addView(new Row(this, R.drawable.ic_monitor, cur.desktop ? "Mobile site" : "Desktop site", null, null).tap(s.then(() -> {
                cur.desktop = !cur.desktop;
                Web.apply(this, cur, cur.web);
                cur.web.reload();
            })));
            if (!Vault.forPage(this, cur.url).isEmpty())
                rows.addView(new Row(this, R.drawable.ic_key, "Fill saved login", null, null).tap(s.then(this::fillLogin)));
        }
        rows.addView(new Row(this, R.drawable.ic_settings, "Settings", null, null).tap(s.then(() -> Panels.settings(this))));
        ScrollView sc = new ScrollView(this);
        sc.addView(rows);
        s.body.addView(sc);
    }

    private void tabSheet() {
        Sheet s = sheet(tabs.size() == 1 ? "1 tab" : tabs.size() + " tabs");
        ListView list = new ListView(this);
        list.setDivider(null);
        BaseAdapter a = new BaseAdapter() {
            @Override public int getCount() { return tabs.size(); }
            @Override public Object getItem(int i) { return tabs.get(i); }
            @Override public long getItemId(int i) { return i; }
            @Override public View getView(int i, View old, ViewGroup g) {
                Tab t = tabs.get(i);
                Row r = old != null ? (Row) old : new Row(Main.this, 0, "", "", button(Main.this, R.drawable.ic_close, "", () -> {}));
                oneLine(r.title).setText(t.name());
                oneLine(r.sub).setText(Parse.host(t.url));
                r.sub.setVisibility(t.url == null ? View.GONE : View.VISIBLE);
                r.site(store.icon(t.url));
                if (t.url == null) { r.site(null); r.icon.setImageResource(R.drawable.ic_home); }
                r.title.setTextColor(t == cur ? accent : ink);
                View x = r.getChildAt(2);
                x.setContentDescription("Close " + t.name());
                x.setOnClickListener(v -> {
                    boolean last = tabs.size() == 1;
                    close(t);
                    if (last) s.close(); else { notifyDataSetChanged(); ((TextView) s.body.getChildAt(1)).setText(tabs.size() == 1 ? "1 tab" : tabs.size() + " tabs"); }
                });
                return r.tap(s.then(() -> { if (tabs.contains(t)) show(t); }));
            }
        };
        list.setAdapter(a);
        list.setSelection(tabs.indexOf(cur));
        s.body.addView(list, lp(W, H, 1));
        buttons(s, "Close all", s.then(() -> {
            for (Tab t : tabs) t.drop();
            tabs.clear();
            cur = null;
            add(new Tab(null));
        }), "New tab", s.then(this::newTab));
    }

    void home() {
        cur.drop();
        Tab t = new Tab(null);
        tabs.set(tabs.indexOf(cur), t);
        cur = null;
        show(t);
    }

    // ---- panels: full screens on top of the page

    LinearLayout panel(String title, View end) {
        LinearLayout p = column(this);
        p.setBackgroundColor(bg);
        Ui.block(p);
        LinearLayout head = new LinearLayout(this);
        head.setGravity(Gravity.CENTER_VERTICAL);
        head.setPadding(dp(4), dp(4), dp(8), dp(4));
        head.addView(button(this, R.drawable.ic_back, "Back", this::closePanel));
        head.addView(oneLine(text(this, title, 20, 2, ink)), margins(lp(0, H, 1), 4, 0, 0, 0));
        if (end != null) head.addView(end);
        p.addView(head);
        root.addView(p, fl(W, W, 0));
        panels.add(p);
        p.setAlpha(0);
        p.setTranslationX(dp(40));
        p.animate().alpha(1).translationX(0).setDuration(200).setInterpolator(EASE).withLayer();
        return p;
    }

    void closePanel() {
        if (panels.isEmpty()) return;
        View p = panels.remove(panels.size() - 1);
        p.animate().alpha(0).translationX(dp(40)).setDuration(160).setInterpolator(EASE).withLayer().withEndAction(() -> root.removeView(p));
        if (panels.isEmpty() && cur.url == null) refresh(cur);
    }

    void clearTop() {
        endEdit();
        if (sheet != null) sheet.close();
        for (View p : panels) root.removeView(p);
        panels.clear();
        fullscreen(null, null);
    }

    // ---- find in page

    private void startFind() {
        endFind();
        findBar = new LinearLayout(this);
        findBar.setGravity(Gravity.CENTER_VERTICAL);
        findBar.setPadding(dp(10), 0, dp(2), 0);
        findBar.setBackgroundColor(bg);
        Ui.block(findBar);
        LinearLayout pill = pill();
        findInput = new EditText(this);
        style(findInput, 16, 1, ink);
        findInput.setBackground(null);
        findInput.setHint("Find in page");
        findInput.setHintTextColor(muted);
        findInput.setSingleLine(true);
        findInput.setPadding(dp(16), 0, dp(4), 0);
        findInput.setImeOptions(EditorInfo.IME_ACTION_SEARCH | EditorInfo.IME_FLAG_NO_FULLSCREEN);
        findInput.setOnEditorActionListener((v, a, e) -> { if (cur.web != null) cur.web.findNext(true); return true; });
        findInput.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) {}
            @Override public void onTextChanged(CharSequence s, int a, int b, int c) {}
            @Override public void afterTextChanged(Editable e) { if (cur.web != null) cur.web.findAllAsync(e.toString()); if (e.length() == 0) findCount.setText(""); }
        });
        pill.addView(findInput, lp(0, W, 1));
        findCount = text(this, "", 13, 0, muted);
        pill.addView(findCount, margins(lp(H, H, 0), 4, 0, 14, 0));
        findBar.addView(pill, lp(0, dp(44), 1));
        findBar.addView(button(this, R.drawable.ic_chevron_up, "Previous", () -> { if (cur.web != null) cur.web.findNext(false); }));
        findBar.addView(button(this, R.drawable.ic_chevron_down, "Next", () -> { if (cur.web != null) cur.web.findNext(true); }));
        findBar.addView(button(this, R.drawable.ic_close, "Close", this::endFind));
        root.addView(findBar, fl(W, dp(BAR), Gravity.BOTTOM));
        findInput.requestFocus();
        findInput.post(() -> { if (findInput != null) getSystemService(InputMethodManager.class).showSoftInput(findInput, 0); });
    }

    void found(int active, int all) { if (findCount != null) findCount.setText(all == 0 ? "None" : (active + 1) + "/" + all); }

    private void endFind() {
        if (findBar == null) return;
        getSystemService(InputMethodManager.class).hideSoftInputFromWindow(root.getWindowToken(), 0);
        root.removeView(findBar);
        findBar = null;
        findInput = null;
        findCount = null;
        if (cur != null && cur.web != null) cur.web.clearMatches();
    }

    // ---- saved logins

    private static final String FIELD = "(function(){var a=document.activeElement;return !!a&&a.tagName=='INPUT'&&/^(password|email|text|tel|)$/.test(a.type)"
            + "&&(a.type!='text'||/user|login|email|mail|phone|account|identifier/i.test(a.name+a.id+a.autocomplete)||!!(a.form||document).querySelector('input[type=password]'))})()";

    private void offerLogin() {
        if (edit != null || findBar != null || sheet != null || !panels.isEmpty() || cur.web == null) return;
        List<Vault.Login> l = Vault.forPage(this, cur.web.getUrl());
        if (l.isEmpty()) return;
        Tab t = cur;
        cur.web.evaluateJavascript(FIELD, r -> {
            if (!"true".equals(r) || t != cur || !keyboard) return;
            chip.setText(l.size() > 1 ? "Fill a saved login" : l.get(0).user.isEmpty() ? "Fill saved password" : "Fill " + l.get(0).user);
            oneLine(chip);
            chip.setVisibility(View.VISIBLE);
        });
    }

    private void fillLogin() {
        List<Vault.Login> l = Vault.forPage(this, cur.web == null ? null : cur.web.getUrl());
        if (l.size() == 1) { fill(l.get(0)); return; }
        if (l.isEmpty()) return;
        Sheet s = sheet("Choose a login");
        LinearLayout rows = column(this);
        for (Vault.Login x : l) rows.addView(new Row(this, R.drawable.ic_key, x.user.isEmpty() ? "No user name" : x.user, x.host, null).tap(s.then(() -> fill(x))));
        ScrollView sc = new ScrollView(this);
        sc.addView(rows);
        s.body.addView(sc);
    }

    private void fill(Vault.Login l) {
        chip.setVisibility(View.GONE);
        // The site is checked again in the page itself, because it may have moved on since the login was offered.
        cur.web.evaluateJavascript("(function(h,u,p){if(location.protocol!='https:'||location.hostname.toLowerCase().replace(/^www\\./,'')!=h)return;"
                + "function set(e,v){if(!e||!v)return;Object.getOwnPropertyDescriptor(HTMLInputElement.prototype,'value').set.call(e,v);"
                + "e.dispatchEvent(new Event('input',{bubbles:true}));e.dispatchEvent(new Event('change',{bubbles:true}))}"
                + "function seen(e){return e.offsetParent!==null&&!e.disabled&&!e.readOnly}"
                + "var a=document.activeElement,all=[].slice.call(document.querySelectorAll('input')).filter(seen),"
                + "pw=a&&a.type=='password'?a:all.filter(function(e){return e.type=='password'})[0],"
                + "names=all.filter(function(e){return /^(text|email|tel)$/.test(e.type)&&(!pw||e.compareDocumentPosition(pw)&4)}),"
                + "us=a&&names.indexOf(a)>=0?a:names[names.length-1];set(us,u);set(pw,p)})("
                + JSONObject.quote(Parse.host(cur.web.getUrl())) + "," + JSONObject.quote(l.user) + "," + JSONObject.quote(l.pass) + ")", null);
    }

    // ---- what a page may ask of the phone

    void fullscreen(View v, WebChromeClient.CustomViewCallback done) {
        FrameLayout decor = (FrameLayout) getWindow().getDecorView();
        WindowInsetsController c = getWindow().getInsetsController();
        if (custom != null) {
            decor.removeView(custom);
            custom = null;
            if (customDone != null) customDone.onCustomViewHidden();
            customDone = null;
            c.show(WindowInsets.Type.systemBars());
            cutout(false);
            setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED);
            getWindow().clearFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        }
        if (v == null) return;
        custom = v;
        customDone = done;
        v.setBackgroundColor(0xFF000000);
        decor.addView(v, fl(W, W, 0));
        c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
        c.hide(WindowInsets.Type.systemBars());
        cutout(true);
        setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE);
        getWindow().addFlags(android.view.WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
    }

    /** Full screen also uses the strip beside the front camera. */
    private void cutout(boolean on) {
        android.view.WindowManager.LayoutParams p = getWindow().getAttributes();
        p.layoutInDisplayCutoutMode = on ? android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES : android.view.WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_DEFAULT;
        getWindow().setAttributes(p);
    }

    boolean pickFiles(ValueCallback<Uri[]> done, WebChromeClient.FileChooserParams p) {
        if (picking != null) picking.onReceiveValue(null);
        picking = done;
        Intent i = new Intent(Intent.ACTION_GET_CONTENT).addCategory(Intent.CATEGORY_OPENABLE);
        List<String> types = new ArrayList<>();
        for (String a : p.getAcceptTypes()) for (String x : a.split(",")) {
            x = x.trim();
            if (x.startsWith(".")) x = android.webkit.MimeTypeMap.getSingleton().getMimeTypeFromExtension(x.substring(1).toLowerCase(java.util.Locale.ROOT));
            if (x == null) { types.clear(); break; } // a kind of file Android has no name for: let every file through
            if (x.contains("/")) types.add(x);
        }
        i.setType(types.size() == 1 ? types.get(0) : "*/*");
        if (types.size() > 1) i.putExtra(Intent.EXTRA_MIME_TYPES, types.toArray(new String[0]));
        i.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, p.getMode() == WebChromeClient.FileChooserParams.MODE_OPEN_MULTIPLE);
        try { startActivityForResult(i, FILES); }
        catch (ActivityNotFoundException e) { picking = null; say("No app on this phone can pick a file"); return false; }
        return true;
    }

    /** Asks the user first, then Android if it hasn't been asked yet. A site is asked about once each time Atlas runs. */
    void allow(String origin, String what, List<String> need, Consumer<Boolean> then) {
        String key = Parse.host(origin) + "/" + what;
        Consumer<Boolean> android = yes -> {
            if (!yes) { then.accept(false); return; }
            allowed.add(key);
            boolean have = true;
            for (String p : need) have &= checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED;
            if (have) { then.accept(true); return; }
            if (asking != null) asking.accept(false);
            asking = then;
            requestPermissions(need.toArray(new String[0]), 1);
        };
        if (allowed.contains(key)) { android.accept(true); return; }
        Sheet s = sheet("Let " + Parse.host(origin) + " " + what + "?");
        boolean[] said = {false};
        buttons(s, "Block", s::close, "Allow", () -> { said[0] = true; s.close(); android.accept(true); });
        s.onClose(() -> { if (!said[0]) android.accept(false); });
    }

    @Override public void onRequestPermissionsResult(int code, String[] p, int[] r) {
        Consumer<Boolean> then = asking;
        asking = null;
        if (then == null) return;
        boolean ok = r.length > 0, any = false;
        for (int x : r) { ok &= x == PackageManager.PERMISSION_GRANTED; any |= x == PackageManager.PERMISSION_GRANTED; }
        then.accept(ok || any && p[0].contains("LOCATION")); // "approximate only" is a yes
    }

    @Override protected void onActivityResult(int code, int result, Intent d) {
        if (code == FILES && picking != null) {
            List<Uri> all = new ArrayList<>();
            if (result == RESULT_OK && d != null) {
                if (d.getClipData() != null) for (int i = 0; i < d.getClipData().getItemCount(); i++) all.add(d.getClipData().getItemAt(i).getUri());
                else if (d.getData() != null) all.add(d.getData());
            }
            all.removeIf(u -> !"content".equals(u.getScheme()));
            picking.onReceiveValue(all.isEmpty() ? null : all.toArray(new Uri[0]));
            picking = null;
        } else if (code == GOOGLE && result == RESULT_OK && d != null && d.getData() != null) Panels.imported(this, d.getData());
        else if (code == DEFAULT && !panels.isEmpty()) { closePanel(); Panels.settings(this); }
    }

    // ---- small things

    /** Back closes what is on top, then goes back in the page, then leaves the tab. */
    @Override public void onBackPressed() {
        if (custom != null) fullscreen(null, null);
        else if (sheet != null) sheet.close();
        else if (edit != null) endEdit();
        else if (!panels.isEmpty()) closePanel();
        else if (findBar != null) endFind();
        else back();
    }

    private void back() {
        if (cur.web != null && cur.error == null && cur.web.canGoBack()) { cur.web.goBack(); return; }
        if (cur.external) { Tab t = cur; moveTaskToBack(true); close(t); return; }
        if (cur.opener != null && tabs.contains(cur.opener)) close(cur);
        else if (cur.url != null) home();
        else moveTaskToBack(true);
    }

    void say(String s) { Toast.makeText(this, s, Toast.LENGTH_SHORT).show(); }

    void copy(String s) {
        getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText(null, s));
        root.performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
        say("Link copied");
    }

    void share(String url) {
        startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, url), null));
    }
}
