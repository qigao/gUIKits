package org.guikits.patterns;

import android.app.Activity;
import android.os.Build;
import android.os.Looper;
import org.guikits.mobile.BackGesture;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

// Run on Android 13+ with the platform BackEvent implementation. The fake
// dispatcher records registration without requiring a window or user input.
public final class SystemBackTest extends Activity implements OnBackInvokedDispatcher, BackGesture.Handler {
    private OnBackInvokedCallback callback;
    private int starts, commits, cancels;
    private boolean right;
    private float sample;

    private static void check(boolean ok) {
        if (!ok) throw new AssertionError();
    }

    @Override public OnBackInvokedDispatcher getOnBackInvokedDispatcher() { return this; }

    @Override public void registerOnBackInvokedCallback(int priority, OnBackInvokedCallback next) {
        check(priority == PRIORITY_DEFAULT && callback == null);
        callback = next;
    }

    @Override public void unregisterOnBackInvokedCallback(OnBackInvokedCallback previous) {
        check(previous == callback);
        callback = null;
    }

    @Override public void onBackStarted(float progress, boolean fromRight) {
        ++starts;
        right = fromRight;
        sample = progress;
    }

    @Override public void onBackProgressed(float progress) { sample = progress; }

    @Override public void onBackCancelled() { ++cancels; }

    @Override public void onBackInvoked() { ++commits; }

    private void checkAnimation() {
        OnBackAnimationCallback animation = (OnBackAnimationCallback) callback;
        animation.onBackStarted(new BackEvent(0, 50, .1f, BackEvent.EDGE_LEFT));
        check(starts == 1 && !right && sample == .1f);
        animation.onBackProgressed(new BackEvent(80, 50, .85f, BackEvent.EDGE_LEFT));
        check(sample == .85f);
        animation.onBackCancelled();
        animation.onBackCancelled();
        animation.onBackProgressed(new BackEvent(80, 50, .4f, BackEvent.EDGE_LEFT));
        check(cancels == 1 && commits == 0 && sample == .85f);
        animation.onBackStarted(new BackEvent(400, 50, .08f, BackEvent.EDGE_RIGHT));
        check(starts == 2 && right && sample == .08f);
        animation.onBackInvoked();
        check(commits == 1);
        if (Build.VERSION.SDK_INT >= 36) {
            animation.onBackStarted(new BackEvent(0, 0, 0, BackEvent.EDGE_NONE));
            animation.onBackProgressed(new BackEvent(0, 0, .6f, BackEvent.EDGE_NONE));
            animation.onBackCancelled();
            check(starts == 2 && sample == .08f && cancels == 1);
        }
    }

    private void run() {
        BackGesture back = new BackGesture(this, this);
        back.setEnabled(true);
        back.setEnabled(true);
        if (Build.VERSION.SDK_INT >= 34) checkAnimation();
        int before = commits;
        OnBackInvokedCallback old = callback;
        old.onBackInvoked();
        check(commits == before + 1);
        back.setEnabled(false);
        check(callback == null);
        back.setEnabled(true);
        old.onBackInvoked();
        check(commits == before + 1);
        if (Build.VERSION.SDK_INT >= 34) {
            OnBackAnimationCallback stale = (OnBackAnimationCallback) old;
            int previousStarts = starts;
            int previousCancels = cancels;
            float previousSample = sample;
            stale.onBackStarted(new BackEvent(0, 50, .3f, BackEvent.EDGE_LEFT));
            stale.onBackProgressed(new BackEvent(80, 50, .5f, BackEvent.EDGE_LEFT));
            stale.onBackCancelled();
            check(starts == previousStarts && cancels == previousCancels && sample == previousSample);

            OnBackAnimationCallback active = (OnBackAnimationCallback) callback;
            active.onBackStarted(new BackEvent(0, 50, .3f, BackEvent.EDGE_LEFT));
            active.onBackStarted(new BackEvent(400, 50, .1f, BackEvent.EDGE_RIGHT));
            check(starts == previousStarts + 2 && right && cancels == previousCancels + 1);
            active.onBackInvoked();
            check(commits == before + 2);
        }
        back.setEnabled(false);
        back.setEnabled(false);
    }

    public static void main(String[] args) {
        if (Looper.myLooper() == null) Looper.prepare();
        new SystemBackTest().run();
        System.out.println("SystemBack passed on API " + Build.VERSION.SDK_INT);
    }
}
