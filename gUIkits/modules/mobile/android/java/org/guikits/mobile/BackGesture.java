package org.guikits.mobile;

import android.app.Activity;
import android.os.Build;
import android.window.BackEvent;
import android.window.OnBackAnimationCallback;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

/** Register only while the foreground screen owns Back. Older hosts use onBackPressed. */
public final class BackGesture {
    public static final int BEGIN = 1, UPDATE = 2, CANCEL = 3, INVOKE = 4;

    public interface Handler {
        void onBack(int phase, float progress);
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
    private static final class Api33 {
        static Runnable register(Activity activity, Handler handler) {
            OnBackInvokedDispatcher dispatcher = activity.getOnBackInvokedDispatcher();
            OnBackInvokedCallback callback = Build.VERSION.SDK_INT >= 34
                    ? new Api34(handler) : () -> handler.onBack(INVOKE, 1);
            dispatcher.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, callback);
            return () -> dispatcher.unregisterOnBackInvokedCallback(callback);
        }
    }

    @android.annotation.TargetApi(34)
    private static final class Api34 implements OnBackAnimationCallback {
        private final Handler handler;

        Api34(Handler handler) { this.handler = handler; }

        @Override public void onBackStarted(BackEvent event) {
            handler.onBack(BEGIN, event.getProgress());
        }

        @Override public void onBackProgressed(BackEvent event) {
            handler.onBack(UPDATE, event.getProgress());
        }

        @Override public void onBackCancelled() { handler.onBack(CANCEL, 0); }
        @Override public void onBackInvoked() { handler.onBack(INVOKE, 1); }
    }
}
