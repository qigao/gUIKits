package org.guikits.mobile;

import android.app.Activity;
import android.os.Build;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

/** Register only while the foreground screen owns Back. Older hosts use onBackPressed. */
public final class BackGesture {
    /** Swipe previews report their starting edge. A button may invoke Back directly. */
    public interface Handler {
        void onBackStarted(float progress, boolean fromRight);
        void onBackProgressed(float progress);
        void onBackCancelled();
        void onBackInvoked();
    }

    private final Activity activity;
    private final Handler handler;
    private Runnable unregister;

    public BackGesture(Activity activity, Handler handler) {
        this.activity = activity;
        this.handler = handler;
    }

    public void setEnabled(boolean enabled) {
        if (Build.VERSION.SDK_INT < 33 || enabled == (unregister != null)) return;
        if (enabled) {
            unregister = Api33.register(activity, handler);
        } else {
            unregister.run();
            unregister = null;
        }
    }

    @android.annotation.TargetApi(33)
    private static class Api33 implements OnBackInvokedCallback {
        Handler handler;

        static Runnable register(Activity activity, Handler handler) {
            OnBackInvokedDispatcher dispatcher = activity.getOnBackInvokedDispatcher();
            Api33 callback = Build.VERSION.SDK_INT >= 34 ? new Api34() : new Api33();
            callback.handler = handler;
            dispatcher.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, callback);
            return () -> {
                // Ignore events already queued for a previous surface or route.
                callback.handler = null;
                dispatcher.unregisterOnBackInvokedCallback(callback);
            };
        }

        @Override public void onBackInvoked() {
            if (handler != null) handler.onBackInvoked();
        }
    }

    @android.annotation.TargetApi(34)
    private static final class Api34 extends Api33 implements OnBackAnimationCallback {
        private boolean edgeSwipe;

        @Override public void onBackStarted(BackEvent event) {
            if (edgeSwipe) onBackCancelled();
            int edge = event.getSwipeEdge();
            // Three-button and hardware Back may send events without an edge.
            edgeSwipe = edge == BackEvent.EDGE_LEFT || edge == BackEvent.EDGE_RIGHT;
            if (handler != null && edgeSwipe)
                handler.onBackStarted(event.getProgress(), edge == BackEvent.EDGE_RIGHT);
        }

        @Override public void onBackProgressed(BackEvent event) {
            if (handler != null && edgeSwipe) handler.onBackProgressed(event.getProgress());
        }

        @Override public void onBackCancelled() {
            if (!edgeSwipe) return;
            edgeSwipe = false;
            if (handler != null) handler.onBackCancelled();
        }

        @Override public void onBackInvoked() {
            edgeSwipe = false;
            super.onBackInvoked();
        }
    }
}
