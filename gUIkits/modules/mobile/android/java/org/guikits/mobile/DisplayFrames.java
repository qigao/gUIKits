package org.guikits.mobile;

import android.os.Build;
import android.os.PowerManager;
import android.os.SystemClock;
import android.view.Choreographer;
import android.view.Display;
import android.view.Surface;
import android.view.SurfaceView;

// Main-thread only. A negative delay sleeps until input, zero requests the next vsync.
public final class DisplayFrames implements Choreographer.FrameCallback {
    public interface Client {
        int draw(long timeNanos, float hz, boolean constrained, double elapsed);
    }

    private final SurfaceView view;
    private final Client client;
    private final PowerManager power;
    private final Choreographer clock = Choreographer.getInstance();
    private final Runnable release = () -> hint(0);
    private boolean active, posted, adjacent, interactionStart;
    private float previousHz;
    private long due, lastFrame, nextPowerCheck;
    private float maximum, requested;
    private boolean saving, hot;

    public DisplayFrames(SurfaceView view, Client client) {
        this.view = view;
        this.client = client;
        power = view.getContext().getSystemService(PowerManager.class);
    }

    public static boolean profiling() {
        return android.util.Log.isLoggable("gUIkitsFrames", android.util.Log.DEBUG);
    }

    public void start() {
        active = true;
        nextPowerCheck = 0;
        Display display = view.getDisplay();
        maximum = 0;
        if (display != null) {
            Display.Mode current = display.getMode();
            for (Display.Mode mode : display.getSupportedModes()) {
                if (mode.getPhysicalWidth() == current.getPhysicalWidth()
                        && mode.getPhysicalHeight() == current.getPhysicalHeight())
                    maximum = Math.max(maximum, mode.getRefreshRate());
            }
        }
        request();
    }

    public void stop() {
        active = false;
        clock.removeFrameCallback(this);
        view.removeCallbacks(release);
        hint(0);
        posted = false;
        lastFrame = 0;
        previousHz = 0;
        adjacent = false;
        interactionStart = false;
    }

    private void hint(float hz) {
        if (Build.VERSION.SDK_INT < 30 || requested == hz) return;
        Surface surface = view.getHolder().getSurface();
        if (surface.isValid()) surface.setFrameRate(hz, Surface.FRAME_RATE_COMPATIBILITY_DEFAULT);
        requested = surface.isValid() ? hz : 0;
    }

    public void request() { schedule(0); }

    // A gesture is already in progress. Apply the rate hint on its first
    // frame, after checking power and thermal limits.
    public void requestInteraction() {
        if (!active) return;
        interactionStart = true;
        request();
    }

    private void schedule(int delayMs) {
        if (!active || delayMs < 0) return;
        long when = SystemClock.uptimeMillis() + delayMs;
        if (posted && when >= due) return;
        if (posted) clock.removeFrameCallback(this);
        // Input is dispatched in the input phase of the next vsync, before
        // animation callbacks. Allow half a period of dispatch jitter.
        adjacent = delayMs == 0 && lastFrame != 0 && previousHz > 0 &&
                System.nanoTime() - lastFrame < 1.5e9 / previousHz;
        posted = true;
        due = when;
        clock.postFrameCallbackDelayed(this, delayMs);
    }

    @Override public void doFrame(long time) {
        posted = false;
        if (!active) return;
        long now = SystemClock.uptimeMillis();
        if (now >= nextPowerCheck) {
            saving = power.isPowerSaveMode();
            hot = Build.VERSION.SDK_INT >= 29 &&
                    power.getCurrentThermalStatus() >= PowerManager.THERMAL_STATUS_SEVERE;
            nextPowerCheck = now + 500;
        }
        boolean limited = saving || hot;
        long spacing = hot ? 66_666_666L : 33_333_333L;
        if (limited && lastFrame != 0 && time - lastFrame < spacing - 500_000L) {
            schedule((int)Math.max(0, (spacing - (time - lastFrame)) / 1_000_000L - 2));
            return;
        }
        // Periodic media polls can be closer than 50 ms without being an animation.
        boolean burst = interactionStart || (adjacent && lastFrame != 0 && time - lastFrame < 50_000_000L);
        interactionStart = false;
        long elapsed = time - lastFrame;
        lastFrame = time;
        // Relinquish the hint at rest, including after a cancelled gesture.
        if (limited || burst) {
            hint(hot ? 15 : saving ? 30 : maximum);
            view.removeCallbacks(release);
            if (requested != 0) view.postDelayed(release, 350);
        }
        Display display = view.getDisplay();
        float hz = display == null ? 60 : display.getRefreshRate();
        if (limited) hz = Math.min(hz, hot ? 15 : 30);
        double seconds = adjacent && previousHz == hz ? elapsed * 1e-9 : 0;
        previousHz = hz;
        int delay = client.draw(time, hz, limited, seconds);
        schedule(delay);
        if (delay == 0 && posted) adjacent = true;
    }
}
