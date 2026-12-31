package uz.atlas.browser;

import android.animation.TimeInterpolator;
import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.Drawable;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.text.TextUtils;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.PathInterpolator;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;

/** Colours (the Windows app's Atlas palette), type and the few building blocks every screen is made of. */
final class Ui {
    static final TimeInterpolator EASE = new PathInterpolator(0.2f, 0, 0, 1);
    static final int W = ViewGroup.LayoutParams.MATCH_PARENT, H = ViewGroup.LayoutParams.WRAP_CONTENT;
    static boolean dark;
    static int bg, bgTop, surface, field, ink, muted, line, accent, onAccent, danger;
    private static float density;
    private static Typeface regular, medium, bold;

    static void init(Context c, boolean night) {
        dark = night;
        density = c.getResources().getDisplayMetrics().density;
        bg = night ? 0xFF0B1020 : 0xFFEDF1F6;
        bgTop = night ? 0xFF141C33 : 0xFFE1E9F8;
        surface = night ? 0xFF131A2B : 0xFFFFFFFF;
        field = night ? 0xFF1D2740 : 0xFFE6EAF2;
        ink = night ? 0xFFE8EDF7 : 0xFF0F172A;
        muted = night ? 0xFF97A3BA : 0xFF5B6476;
        line = night ? 0xFF222B40 : 0xFFE1E6EE;
        accent = night ? 0xFF5B8CFF : 0xFF2F6BFF;
        onAccent = night ? 0xFF0B1020 : 0xFFFFFFFF;
        danger = night ? 0xFFFF8A8A : 0xFFC62828;
        if (regular == null) {
            regular = font(c, "Regular", 400);
            medium = font(c, "Medium", 500);
            bold = font(c, "Semibold", 600);
        }
    }

    private static Typeface font(Context c, String name, int weight) {
        // The font files come in at build time (their licence bars keeping them in the repo), so a local build may lack them.
        try { return Typeface.createFromAsset(c.getAssets(), "fonts/MiSansLatin-" + name + ".ttf"); }
        catch (RuntimeException e) { return Typeface.create(Typeface.DEFAULT, weight, false); }
    }

    static int dp(float v) { return Math.round(v * density); }

    static GradientDrawable round(int color, float radius) {
        GradientDrawable d = new GradientDrawable();
        d.setColor(color);
        d.setCornerRadius(dp(radius));
        return d;
    }

    /** Keeps taps from reaching what lies behind, without becoming something the keyboard can focus. */
    static void block(View v) {
        v.setClickable(true);
        v.setFocusable(false);
    }

    static Drawable press(Drawable content, float radius) {
        return new RippleDrawable(ColorStateList.valueOf(dark ? 0x24FFFFFF : 0x180F172A), content, round(Color.WHITE, radius));
    }

    /** weight: 0 regular, 1 medium, 2 semibold */
    static TextView text(Context c, CharSequence s, float sp, int weight, int color) {
        TextView t = new TextView(c);
        style(t, sp, weight, color);
        t.setText(s);
        return t;
    }

    static void style(TextView t, float sp, int weight, int color) {
        t.setTypeface(weight == 0 ? regular : weight == 1 ? medium : bold);
        t.setTextSize(sp);
        t.setTextColor(color);
        t.setIncludeFontPadding(false);
        t.setLineSpacing(0, 1.18f);
    }

    static TextView oneLine(TextView t) {
        t.setSingleLine(true);
        t.setEllipsize(TextUtils.TruncateAt.END);
        return t;
    }

    static ImageView icon(Context c, int res, int color) {
        ImageView v = new ImageView(c);
        v.setImageResource(res);
        v.setImageTintList(ColorStateList.valueOf(color));
        v.setScaleType(ImageView.ScaleType.FIT_CENTER);
        return v;
    }

    /** A 48dp touch target around a 22dp icon. */
    static ImageView button(Context c, int res, String label, Runnable tap) {
        ImageView v = icon(c, res, ink);
        v.setPadding(dp(13), dp(13), dp(13), dp(13));
        v.setBackground(press(null, 24));
        v.setContentDescription(label);
        v.setOnClickListener(x -> tap.run());
        v.setLayoutParams(new LinearLayout.LayoutParams(dp(48), dp(48)));
        return v;
    }

    static LinearLayout column(Context c) {
        LinearLayout l = new LinearLayout(c);
        l.setOrientation(LinearLayout.VERTICAL);
        return l;
    }

    static LinearLayout.LayoutParams lp(int w, int h, float weight) { return new LinearLayout.LayoutParams(w, h, weight); }

    static LinearLayout.LayoutParams margins(LinearLayout.LayoutParams p, float l, float t, float r, float b) {
        p.setMargins(dp(l), dp(t), dp(r), dp(b));
        return p;
    }

    static FrameLayout.LayoutParams fl(int w, int h, int gravity) { return new FrameLayout.LayoutParams(w, h, gravity); }

    /** One line of a list: icon, title, optional second line, optional view at the end. */
    static final class Row extends LinearLayout {
        final ImageView icon;
        final TextView title, sub;

        Row(Context c, int res, CharSequence t, CharSequence s, View end) {
            super(c);
            setGravity(Gravity.CENTER_VERTICAL);
            setMinimumHeight(dp(56));
            setPadding(dp(20), dp(8), dp(end == null ? 20 : 8), dp(8));
            icon = icon(c, res == 0 ? R.drawable.ic_globe : res, muted);
            LayoutParams ip = lp(dp(22), dp(22), 0);
            ip.setMarginEnd(dp(16));
            addView(icon, ip);
            LinearLayout words = column(c);
            title = text(c, t, 16, 1, ink);
            sub = text(c, s, 13, 0, muted);
            sub.setPadding(0, dp(3), 0, 0);
            words.addView(title);
            words.addView(sub);
            sub.setVisibility(s == null ? GONE : VISIBLE);
            addView(words, lp(0, H, 1));
            if (end != null) addView(end);
        }

        Row tap(Runnable r) {
            setBackground(press(null, 0));
            setOnClickListener(v -> r.run());
            return this;
        }

        void site(Bitmap b) {
            icon.setImageTintList(b == null ? ColorStateList.valueOf(muted) : null);
            if (b == null) icon.setImageResource(R.drawable.ic_globe); else icon.setImageBitmap(b);
        }
    }

    static TextView action(Context c, String label, boolean main, Runnable tap) {
        TextView t = text(c, label, 15, 2, main ? onAccent : ink);
        t.setGravity(Gravity.CENTER);
        t.setMinHeight(dp(48));
        t.setPadding(dp(20), dp(12), dp(20), dp(12));
        t.setBackground(press(round(main ? accent : field, 24), 24));
        t.setOnClickListener(v -> tap.run());
        return t;
    }
}
