package org.guikits.pocketnotes;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.Bundle;
import android.os.Debug;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.PixelCopy;
import android.view.MotionEvent;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;

import java.io.File;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import java.util.function.BooleanSupplier;

// Only in the isolated .soak APK. Exercise the shipping Activity and JNI entry points.
public final class LifecycleSoak extends Instrumentation {
    // Opaque, in-process Activity to cause a real pause/stop/resume without
    // sending input or changing global display settings on a connected device.
    public static final class Cover extends Activity {}

    private volatile Activity resumed;
    private volatile boolean notesStopped;
    private Bundle args;
    private SurfaceView preview;
    private EditText editor;
    private final Handler main = new Handler(Looper.getMainLooper());

    @Override public void onCreate(Bundle arguments) {
        args = arguments;
        start();
    }

    @Override public void callActivityOnResume(Activity activity) {
        super.callActivityOnResume(activity);
        if (activity instanceof NotesActivity) notesStopped = false;
        resumed = activity;
    }

    @Override public void callActivityOnPause(Activity activity) {
        resumed = null;
        super.callActivityOnPause(activity);
    }

    @Override public void callActivityOnStop(Activity activity) {
        super.callActivityOnStop(activity);
        if (activity instanceof NotesActivity) notesStopped = true;
    }

    private void coverAndResume() {
        Activity original = resumed;
        runOnMainSync(() -> original.startActivity(new Intent(original, Cover.class)));
        await("stopped behind cover", () -> notesStopped && resumed instanceof Cover
                && !preview.getHolder().getSurface().isValid());
        runOnMainSync(() -> resumed.finish());
        await("foreground return", () -> resumed == original && original.hasWindowFocus()
                && preview.getHolder().getSurface().isValid());
    }

    private void await(String stage, BooleanSupplier condition) {
        long until = SystemClock.uptimeMillis() + 10000;
        do {
            boolean[] ready = {false};
            runOnMainSync(() -> ready[0] = condition.getAsBoolean());
            if (ready[0]) return;
            SystemClock.sleep(30);
        } while (SystemClock.uptimeMillis() < until);
        throw new AssertionError("Timeout waiting for " + stage);
    }

    private void findViews(View v) {
        if (v instanceof SurfaceView) preview = (SurfaceView) v;
        if (v instanceof EditText) editor = (EditText) v;
        if (v instanceof ViewGroup group) {
            for (int i = 0; i < group.getChildCount(); i++) findViews(group.getChildAt(i));
        }
    }

    private void waitForActivity(Activity previous) {
        await("resumed Activity", () -> resumed != null && resumed != previous && resumed.hasWindowFocus());
        runOnMainSync(() -> {
            preview = null;
            editor = null;
            findViews(resumed.getWindow().getDecorView());
        });
        if (preview == null || editor == null) throw new AssertionError("Missing notes UI");
        await("new Surface", () -> preview.getHolder().getSurface().isValid());
    }

    // Sample the lower half of the preview, excluding the toolbar and native editor.
    private void checkPreview() throws InterruptedException {
        Bitmap bitmap = Bitmap.createBitmap(240, 240, Bitmap.Config.ARGB_8888);
        try {
            for (int attempt = 0; attempt < 50; attempt++) {
                CountDownLatch done = new CountDownLatch(1);
                int[] status = {-1};
                runOnMainSync(() -> PixelCopy.request(preview, bitmap, result -> {
                    status[0] = result;
                    done.countDown();
                }, main));
                if (!done.await(3, TimeUnit.SECONDS)) throw new AssertionError("PixelCopy timeout");
                if (status[0] == PixelCopy.SUCCESS) {
                    int ink = 0;
                    for (int y = 120; y < 230; y++) {
                        for (int x = 12; x < 228; x++) {
                            if ((bitmap.getPixel(x, y) & 255) < 160) ink++;
                        }
                    }
                    if (ink > 50 && ink < 20000) return;
                } else if (status[0] != PixelCopy.ERROR_SOURCE_NO_DATA) {
                    throw new AssertionError("PixelCopy error " + status[0]);
                }
                SystemClock.sleep(50);
            }
            throw new AssertionError("Missing Markdown pixels after surface recovery");
        } finally {
            bitmap.recycle();
        }
    }

    private void touch(long start, long time, int action, float position) {
        runOnMainSync(() -> {
            MotionEvent event = MotionEvent.obtain(start, time, action, preview.getWidth() / 2f,
                    preview.getHeight() * position, 0);
            try {
                preview.dispatchTouchEvent(event);
            } finally {
                event.recycle();
            }
        });
    }

    private void copyPreview(Bitmap bitmap) throws InterruptedException {
        CountDownLatch done = new CountDownLatch(1);
        int[] status = {-1};
        runOnMainSync(() -> PixelCopy.request(preview, bitmap, result -> {
            status[0] = result;
            done.countDown();
        }, main));
        if (!done.await(3, TimeUnit.SECONDS) || status[0] != PixelCopy.SUCCESS)
            throw new AssertionError("Cannot sample moving preview");
    }

    private void tapTheme() {
        runOnMainSync(() -> {
            float density = preview.getResources().getDisplayMetrics().density;
            long time = SystemClock.uptimeMillis();
            for (int action : new int[]{MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP}) {
                MotionEvent event = MotionEvent.obtain(time, time, action, 38 * density, 34 * density, 0);
                try {
                    preview.dispatchTouchEvent(event);
                } finally {
                    event.recycle();
                }
            }
        });
    }

    private void checkMotion() throws InterruptedException {
        if (!android.animation.ValueAnimator.areAnimatorsEnabled()) return;
        // Use a deterministic input history. Copy only this Activity's Surface.
        Bitmap before = Bitmap.createBitmap(180, 240, Bitmap.Config.ARGB_8888);
        Bitmap after = Bitmap.createBitmap(180, 240, Bitmap.Config.ARGB_8888);
        try {
            SystemClock.sleep(400);
            tapTheme();
            SystemClock.sleep(55);
            copyPreview(before);
            SystemClock.sleep(420);
            copyPreview(after);
            if (before.sameAs(after)) throw new AssertionError("No intermediate theme frame");
            copyPreview(before);
            SystemClock.sleep(100);
            copyPreview(after);
            if (!before.sameAs(after)) throw new AssertionError("Theme animation did not settle");
            tapTheme();
            SystemClock.sleep(430);
            long t = SystemClock.uptimeMillis() - 80;
            touch(t, t, MotionEvent.ACTION_DOWN, 0.88f);
            for (int i = 1; i <= 4; i++)
                touch(t, t + 16 * i, MotionEvent.ACTION_MOVE, 0.88f - 0.065f * i);
            touch(t, t + 80, MotionEvent.ACTION_UP, 0.555f);
            SystemClock.sleep(60);
            copyPreview(before);
            SystemClock.sleep(100);
            copyPreview(after);
            if (before.sameAs(after)) throw new AssertionError("No motion after finger release");

            t = SystemClock.uptimeMillis();
            touch(t, t, MotionEvent.ACTION_DOWN, 0.8f);
            touch(t, t + 1, MotionEvent.ACTION_CANCEL, 0.8f);
            SystemClock.sleep(80);
            copyPreview(before);
            SystemClock.sleep(150);
            copyPreview(after);
            if (!before.sameAs(after)) throw new AssertionError("Touch did not stop the fling");
        } finally {
            before.recycle();
            after.recycle();
        }
    }

    private static int count(String directory) {
        String[] files = new File(directory).list();
        if (files == null) throw new AssertionError("Cannot read " + directory);
        return files.length;
    }

    private static final class Usage {
        final long nativeKiB = Debug.getNativeHeapAllocatedSize() / 1024;
        final long pssKiB = Debug.getPss();
        final int fds = count("/proc/self/fd");
        final int threads = count("/proc/self/task");
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        int cycle = 0;
        try {
            int cycles = Integer.parseInt(args.getString("cycles", "30"));
            if (cycles < 10 || cycles > 1000000) throw new IllegalArgumentException("cycles");
            startActivitySync(new Intent(getTargetContext(), NotesActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            waitForActivity(null);
            StringBuilder document = new StringBuilder();
            for (int i = 0; i < 40; i++) document.append("## Section ").append(i)
                    .append("\n\n中文 **Markdown** and code\n\n- alpha\n- beta\n\n");
            Usage base = null;
            for (cycle = -4; cycle <= cycles; cycle++) {
                String draft = "# Draft " + cycle + "\n\n" + document;
                runOnMainSync(() -> editor.setText(draft));
                checkPreview();
                if (cycle == 0) checkMotion();
                runOnMainSync(() -> preview.setVisibility(View.INVISIBLE));
                await("surface teardown", () -> !preview.getHolder().getSurface().isValid());
                runOnMainSync(() -> preview.setVisibility(View.VISIBLE));
                await("surface resume", () -> preview.getHolder().getSurface().isValid());
                checkPreview();
                if (cycle % 5 == 0) {
                    coverAndResume();
                    checkPreview();
                }
                Activity old = resumed;
                runOnMainSync(old::recreate);
                waitForActivity(old);
                await("restored draft", () -> draft.contentEquals(editor.getText()));
                checkPreview();

                if (cycle < 0 || (cycle % 10 != 0 && cycle != cycles)) continue;
                waitForIdleSync();
                Usage now = new Usage();
                if (cycle == 0) base = now;
                Bundle sample = new Bundle();
                sample.putInt("cycle", cycle);
                sample.putLong("nativeKiB", now.nativeKiB);
                sample.putLong("pssKiB", now.pssKiB);
                sample.putInt("fds", now.fds);
                sample.putInt("threads", now.threads);
                sendStatus(1, sample);
                if (now.nativeKiB > base.nativeKiB + 32768 || now.pssKiB > base.pssKiB + 98304
                        || now.fds > base.fds + 32 || now.threads > base.threads + 8) {
                    throw new AssertionError("Resource growth exceeded lifecycle budget");
                }
            }
            result.putInt("completedCycles", cycles);
            finish(Activity.RESULT_OK, result);
        } catch (Exception | AssertionError failure) {
            result.putString("failure", "cycle " + cycle + " " + failure);
            finish(Activity.RESULT_CANCELED, result);
        }
    }
}
