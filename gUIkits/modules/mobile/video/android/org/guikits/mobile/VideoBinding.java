package org.guikits.mobile;

import android.os.Handler;
import android.os.HandlerThread;
import java.util.concurrent.CountDownLatch;

// One video owner per binding. Only window work belongs on this looper.
// Construct, bind, revoke and detach on the UI owner. Producers may post
// a revision from any thread. Stale posts cannot touch a replacement view.
public final class VideoBinding {
    private final HandlerThread thread = new HandlerThread("Video presentation");
    private final Handler handler;
    private final Runnable release;
    private volatile int revision;
    private CountDownLatch detached = new CountDownLatch(0);

    public VideoBinding(Runnable release) {
        this.release = release;
        thread.start();
        handler = new Handler(thread.getLooper());
    }

    public void bind(int id) {
        if (id == 0 || revision != 0) throw new IllegalStateException("Invalid video binding");
        revision = id;
    }

    public void post(int id, Runnable render) { postDelayed(id, render, 0); }

    public void postDelayed(int id, Runnable render, long delay) {
        if (id == 0 || id != revision) return;
        handler.postDelayed(() -> {
            if (id == revision) render.run();
        }, delay);
    }

    public void revoke() {
        if (revision == 0) return;
        revision = 0;
        CountDownLatch done = new CountDownLatch(1);
        detached = done;
        handler.post(() -> {
            try { release.run(); }
            finally { done.countDown(); }
        });
    }

    // Android requires the last window access to finish before returning.
    // Camera open/close, JPEG decode and service shutdown cannot delay this.
    public void detach() {
        revoke();
        boolean interrupted = false;
        for (;;) {
            try { detached.await(); break; }
            catch (InterruptedException ignored) { interrupted = true; }
        }
        if (interrupted) Thread.currentThread().interrupt();
    }

    public void destroy() {
        detach();
        thread.quitSafely();
    }
}
