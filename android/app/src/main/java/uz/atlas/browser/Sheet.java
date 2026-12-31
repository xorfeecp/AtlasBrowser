package uz.atlas.browser;

import static uz.atlas.browser.Ui.*;

import android.content.Context;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.VelocityTracker;
import android.view.View;
import android.widget.FrameLayout;
import android.widget.LinearLayout;

/** The one kind of pop-up: a panel that comes up from the bottom, next to the thumb. */
final class Sheet extends FrameLayout {
    final LinearLayout body;
    private final View scrim;
    private Runnable closed;
    private boolean closing;

    Sheet(Context c, FrameLayout host, String title) {
        super(c);
        scrim = new View(c);
        scrim.setBackgroundColor(dark ? 0x99000000 : 0x660F172A);
        scrim.setOnClickListener(v -> close());
        scrim.setContentDescription("Close");
        addView(scrim, fl(W, W, 0));
        body = column(c);
        GradientDrawable bgShape = round(surface, 0);
        float r = dp(24);
        bgShape.setCornerRadii(new float[]{r, r, r, r, 0, 0, 0, 0});
        body.setBackground(bgShape);
        body.setClickable(true);
        body.setPadding(0, 0, 0, dp(8));
        LayoutParams p = fl(W, H, Gravity.BOTTOM);
        p.topMargin = dp(56);
        addView(body, p);
        body.addView(grip(c), lp(W, dp(24), 0));
        if (title != null) {
            View t = text(c, title, 18, 2, ink);
            t.setPadding(dp(20), dp(4), dp(20), dp(12));
            body.addView(t);
        }
        host.addView(this, fl(W, W, 0));
        scrim.setAlpha(0);
        body.setVisibility(INVISIBLE);
        body.post(() -> {
            body.setTranslationY(body.getHeight());
            body.setVisibility(VISIBLE);
            body.animate().translationY(0).setDuration(240).setInterpolator(EASE).withLayer();
            scrim.animate().alpha(1).setDuration(180);
        });
    }

    private View grip(Context c) {
        FrameLayout f = new FrameLayout(c);
        View bar = new View(c);
        bar.setBackground(round(line, 2));
        f.addView(bar, fl(dp(36), dp(4), Gravity.CENTER));
        f.setOnTouchListener(new OnTouchListener() {
            float from;
            VelocityTracker speed;
            @Override public boolean onTouch(View v, MotionEvent e) {
                if (e.getActionMasked() == MotionEvent.ACTION_DOWN) { from = e.getRawY(); speed = VelocityTracker.obtain(); }
                if (speed == null) return true;
                float dy = Math.max(0, e.getRawY() - from);
                MotionEvent abs = MotionEvent.obtain(e);
                abs.setLocation(e.getRawX(), e.getRawY());
                speed.addMovement(abs);
                abs.recycle();
                if (e.getActionMasked() == MotionEvent.ACTION_MOVE) body.setTranslationY(dy);
                else if (e.getActionMasked() != MotionEvent.ACTION_DOWN) {
                    speed.computeCurrentVelocity(1000);
                    if (dy > body.getHeight() / 3f || speed.getYVelocity() > dp(500)) close();
                    else body.animate().translationY(0).setDuration(160);
                    speed.recycle();
                    speed = null;
                }
                return true;
            }
        });
        return f;
    }

    Sheet onClose(Runnable r) { closed = r; return this; }

    void close() {
        if (closing) return;
        closing = true;
        if (closed != null) closed.run();
        scrim.animate().alpha(0).setDuration(160);
        body.animate().translationY(body.getHeight()).setDuration(180).setInterpolator(EASE).withLayer().withEndAction(() -> {
            if (getParent() != null) ((FrameLayout) getParent()).removeView(this);
        });
    }

    /** Closes, then does it, so the action never competes with the animation for the main thread. */
    Runnable then(Runnable r) { return () -> { close(); Store.ui.postDelayed(r, 120); }; }
}
