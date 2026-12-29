package org.guikits.telemoji;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.graphics.Bitmap;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.PixelCopy;
import android.view.SurfaceView;
import android.view.View;
import android.view.ViewGroup;


import java.io.FileOutputStream;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;

// Exercise the shipping gesture handler and JNI renderer without injecting device-wide input.
public final class NavigationTest extends Instrumentation {
    private TelemojiActivity activity;
    private SurfaceView surface;
    private Bitmap cachedPreview;
    private int viewportWidth, viewportHeight;
    private int differingPixels;
    private int dragFrames;
    private int warmTrials;
    private boolean testScroll, testActions, testSheets, testAttachments, testVoiceDenied, testMusic;
    private final Handler main = new Handler(Looper.getMainLooper());

    @Override public void onCreate(Bundle arguments) {
        dragFrames = Integer.parseInt(arguments.getString("dragFrames", "0"));
        warmTrials = Integer.parseInt(arguments.getString("warmTrials", "0"));
        testAttachments = Boolean.parseBoolean(arguments.getString("attachments", "false"));
        testMusic = Boolean.parseBoolean(arguments.getString("music", "false"));
        testVoiceDenied = Boolean.parseBoolean(arguments.getString("voiceDenied", "false"));
        testSheets = Boolean.parseBoolean(arguments.getString("sheets", "false"));
        testActions = Boolean.parseBoolean(arguments.getString("actions", "false"));
        testScroll = Boolean.parseBoolean(arguments.getString("scroll", "false"));
        start();
    }

    private void findSurface(View view) {
        if (view instanceof SurfaceView) surface = (SurfaceView) view;
        if (view instanceof ViewGroup) {
            ViewGroup group = (ViewGroup) view;
            for (int i = 0; i < group.getChildCount(); i++) findSurface(group.getChildAt(i));
        }
    }

    // A glyph may round differently when rasterized at two screen positions.
    // Reject any channel error above one 8-bit step or widespread differences.
    private void comparePreview(Bitmap reference) {
        int width = reference.getWidth(), height = reference.getHeight();
        int[] expected = new int[width], actual = new int[width];
        for (int y = 0; y < height; ++y) {
            reference.getPixels(expected, 0, width, 0, y, width, 1);
            cachedPreview.getPixels(actual, 0, width, 0, y, width, 1);
            for (int x = 0; x < width; ++x) {
                if (actual[x] == expected[x]) continue;
                differingPixels++;
                for (int shift = 0; shift < 32; shift += 8) {
                    int delta = ((actual[x] >>> shift) & 255) - ((expected[x] >>> shift) & 255);
                    if (Math.abs(delta) > 1)
                        throw new AssertionError("Preview mismatch at " + x + "," + y + " delta " + delta);
                }
            }
        }
        if (differingPixels > width * height / 1000)
            throw new AssertionError("Too many rounding differences " + differingPixels);
    }

    private Bitmap capture(String name) throws Exception {
        Bitmap pixels = Bitmap.createBitmap(viewportWidth, viewportHeight, Bitmap.Config.ARGB_8888);
        CountDownLatch done = new CountDownLatch(1);
        int[] status = {-1};
        runOnMainSync(() -> {
            if (surface.getWidth() != viewportWidth || surface.getHeight() != viewportHeight) {
                done.countDown();
                return;
            }
            try {
                PixelCopy.request(surface, pixels, result -> {
                    status[0] = result;
                    done.countDown();
                }, main);
            } catch (IllegalArgumentException invalidSurface) {
                // The Activity may have lost its surface between samples.
                status[0] = PixelCopy.ERROR_SOURCE_INVALID;
                done.countDown();
            }
        });
        if (!done.await(3, TimeUnit.SECONDS)) throw new AssertionError(name + " PixelCopy timeout");
        if (status[0] == -1)
            throw new AssertionError(name + " viewport changed from " + viewportWidth + "x" + viewportHeight
                    + " to " + surface.getWidth() + "x" + surface.getHeight());
        if (status[0] != PixelCopy.SUCCESS)
            throw new AssertionError(name + " PixelCopy failed " + status[0]);
        try (FileOutputStream out = activity.openFileOutput(name + ".png", 0)) {
            pixels.compress(Bitmap.CompressFormat.PNG, 100, out);
        }
        return pixels;
    }

    private Bitmap frame(String name) throws Exception {
        Bitmap pixels = capture(name);
        if ("preview".equals(name)) cachedPreview = pixels.copy(Bitmap.Config.ARGB_8888, false);
        if ("warm".equals(name)) comparePreview(pixels);
        if ("reference".equals(name) || "expired".equals(name)) {
            differingPixels = 0;
            comparePreview(pixels);
            if (dragFrames == 0 || "expired".equals(name)) cachedPreview.recycle();
        }
        // Compare the toolbar only. Selecting a chat can change the unread count below it.
        Bitmap toolbar = Bitmap.createBitmap(pixels, 0, 0, pixels.getWidth(),
                Math.round(64 * surface.getResources().getDisplayMetrics().density));
        pixels.recycle();
        return toolbar;
    }

    // Keep the five bundled chats scrollable even on a tall phone. Run
    // identical drags with a cancel and a release, then compare pixels.
    private void swipe(float from, float to, int end) {
        runOnMainSync(() -> {
            long start = SystemClock.uptimeMillis() - 36;
            float density = surface.getResources().getDisplayMetrics().density;
            for (int i = 0; i < 4; ++i) {
                int action = i == 0 ? MotionEvent.ACTION_DOWN : i == 3 ? end : MotionEvent.ACTION_MOVE;
                float y = from + (to - from) * Math.min(i, 2) / 2;
                MotionEvent event = MotionEvent.obtain(start, start + 12L * i, action,
                        120 * density, y * density, 0);
                surface.dispatchTouchEvent(event);
                event.recycle();
            }
        });
    }

    private void rowTouch(long start, int action, float x) {
        runOnMainSync(() -> {
            float density = surface.getResources().getDisplayMetrics().density;
            MotionEvent event = MotionEvent.obtain(start, SystemClock.uptimeMillis(), action,
                    x * density, 200 * density, 0);
            surface.dispatchTouchEvent(event);
            event.recycle();
        });
    }

    private void swipeRow(int end) {
        long start = SystemClock.uptimeMillis();
        rowTouch(start, MotionEvent.ACTION_DOWN, 250);
        rowTouch(start, MotionEvent.ACTION_MOVE, 136);
        rowTouch(start, end, 136);
        SystemClock.sleep(500);
    }

    private void sheetTouch(long start, int phase, float x, float y) {
        runOnMainSync(() -> {
            float density = surface.getResources().getDisplayMetrics().density;
            MotionEvent event = MotionEvent.obtain(start, SystemClock.uptimeMillis(), phase,
                    x * density, y * density, 0);
            surface.dispatchTouchEvent(event);
            event.recycle();
        });
    }

    private void sheetTap(float x, float y) {
        long start = SystemClock.uptimeMillis();
        sheetTouch(start, MotionEvent.ACTION_DOWN, x, y);
        sheetTouch(start, MotionEvent.ACTION_UP, x, y);
    }

    private void pollInput(String value, int action) {
        boolean[] accepted = {false};
        runOnMainSync(() -> {
            android.view.inputmethod.EditorInfo info = new android.view.inputmethod.EditorInfo();
            android.view.inputmethod.InputConnection connection = surface.onCreateInputConnection(info);
            if (connection == null || (info.imeOptions &
                    android.view.inputmethod.EditorInfo.IME_MASK_ACTION) != action) return;
            accepted[0] = connection.commitText(value, 1) && connection.performEditorAction(action);
        });
        if (!accepted[0]) throw new AssertionError("Poll keyboard action failed for " + value);
        SystemClock.sleep(250);
    }

    private void checkVoiceDenied(Bundle result) throws Exception {
        String[] requested = activity.getPackageManager().getPackageInfo(activity.getPackageName(),
                android.content.pm.PackageManager.GET_PERMISSIONS).requestedPermissions;
        if (requested != null && java.util.Arrays.asList(requested).contains(android.Manifest.permission.RECORD_AUDIO))
            throw new AssertionError("This check requires a build without microphone access");
        boolean[] deniedCall = {false};
        runOnMainSync(() -> {
            try (org.guikits.mobile.CallAudio call = new org.guikits.mobile.CallAudio(activity, () -> {})) {
                deniedCall[0] = !call.start(true) && call.routes().isEmpty() && !call.echoEnabled();
            }
        });
        if (!deniedCall[0]) throw new AssertionError("Call started without permission");
        result.putString("callDenied", "PASS");
        float density = surface.getResources().getDisplayMetrics().density;
        sheetTap(120, 199);
        SystemClock.sleep(550);
        Bitmap before = capture("voice-before");
        sheetTap(viewportWidth / density - 36, viewportHeight / density - 39);
        SystemClock.sleep(850);
        Bitmap denied = capture("voice-denied");
        if (before.sameAs(denied)) throw new AssertionError("No unavailable feedback");
        denied.recycle();
        SystemClock.sleep(2400);
        Bitmap after = capture("voice-after");
        if (!before.sameAs(after)) throw new AssertionError("Denied recording changed chat");
        before.recycle();
        after.recycle();
        runOnMainSync(activity::onBackInvoked);
        SystemClock.sleep(550);
        result.putString("voiceDenied", "PASS");
    }

    private void checkSheets(Bundle result) throws Exception {
        final int fullHeight = viewportHeight;
        float density = surface.getResources().getDisplayMetrics().density;
        float w = viewportWidth / density, h = fullHeight / density;
        sheetTap(120, 199);
        SystemClock.sleep(550);
        sheetTap(w - 91, h - 39);
        SystemClock.sleep(550);
        Bitmap attachments = capture("sheet-open");
        long start = SystemClock.uptimeMillis();
        sheetTouch(start, MotionEvent.ACTION_DOWN, w / 2, h - 260);
        sheetTouch(start, MotionEvent.ACTION_MOVE, w / 2, h - 82);
        SystemClock.sleep(120);
        Bitmap dragging = capture("sheet-drag");
        if (attachments.sameAs(dragging)) throw new AssertionError("Sheet did not follow the drag");
        dragging.recycle();
        sheetTouch(start, MotionEvent.ACTION_CANCEL, w / 2, h - 82);
        SystemClock.sleep(550);
        Bitmap restored = capture("sheet-restored");
        if (!attachments.sameAs(restored)) throw new AssertionError("Cancelled sheet changed pixels");
        attachments.recycle();
        restored.recycle();

        sheetTap(w / 2, h - 44);
        SystemClock.sleep(850);
        runOnMainSync(() -> viewportHeight = surface.getHeight());
        result.putInt("fullHeightPx", fullHeight);
        result.putInt("pollHeightPx", viewportHeight);
        capture("sheet-keyboard").recycle();
        pollInput("Where should we meet?", android.view.inputmethod.EditorInfo.IME_ACTION_NEXT);
        pollInput("Park", android.view.inputmethod.EditorInfo.IME_ACTION_NEXT);
        pollInput("Library", android.view.inputmethod.EditorInfo.IME_ACTION_DONE);
        SystemClock.sleep(550);
        viewportHeight = fullHeight;
        Bitmap draft = capture("sheet-draft");
        runOnMainSync(activity::onBackInvoked);
        SystemClock.sleep(550);
        Bitmap closed = capture("sheet-back");
        if (closed.sameAs(draft)) throw new AssertionError("Back did not dismiss the poll");
        draft.recycle();
        sheetTap(w - 91, h - 39);
        SystemClock.sleep(550);
        start = SystemClock.uptimeMillis();
        sheetTouch(start, MotionEvent.ACTION_DOWN, w / 2, h - 260);
        sheetTouch(start, MotionEvent.ACTION_MOVE, w / 2, h - 65);
        sheetTouch(start, MotionEvent.ACTION_UP, w / 2, h - 65);
        SystemClock.sleep(550);
        Bitmap dropped = capture("sheet-closed");
        if (!closed.sameAs(dropped)) throw new AssertionError("Sheet dismissal changed the thread");
        dropped.recycle();
        closed.recycle();
        runOnMainSync(activity::onBackInvoked);
        SystemClock.sleep(550);
        result.putString("sheets", "PASS");
    }

    private void checkAttachments(Bundle result) throws Exception {
        AttachmentMonitor monitor = new AttachmentMonitor(activity);
        addMonitor(monitor);
        try {
            float density = surface.getResources().getDisplayMetrics().density;
            float w = viewportWidth / density, h = viewportHeight / density;
            sheetTap(120, 199);
            SystemClock.sleep(550);
            Bitmap before = capture("import-before");
            for (int i = 0; i < 4; ++i) {
                sheetTap(w - 91, h - 39);
                SystemClock.sleep(550);
                if (i == 0) capture("import-menu").recycle();
                sheetTap(w / 2, h - 199 + (i == 0 ? 0 : i - 1) * 52);
                SystemClock.sleep(520);
                monitor.check(i + 1);
                Bitmap image = capture("import-" + i);
                if (i == 0 && !before.sameAs(image)) throw new AssertionError("Cancel changed chat");
                if (i == 1 || i == 2) {
                    int colored = 0;
                    for (int y = 0; y < viewportHeight; y += 4)
                        for (int x = 0; x < viewportWidth; x += 4)
                            if (image.getPixel(x, y) == AttachmentMonitor.COLOR) ++colored;
                    if (colored < 50) throw new AssertionError("Missing thumbnail " + i);
                }
                image.recycle();
                if (i == 0) continue;
                sheetTap(w - 122, h - 161);
                SystemClock.sleep(180);
                monitor.verifyShare(i);
                SystemClock.sleep(3400); // Let the local demo reply settle.
            }
            before.recycle();
            runOnMainSync(activity::onBackInvoked);
            SystemClock.sleep(550);
            result.putString("attachments", "PASS");
        } finally {
            removeMonitor(monitor);
        }
    }

    private Bitmap awaitRowChange(String name, Bitmap baseline) throws Exception {
        long deadline = SystemClock.uptimeMillis() + 1500;
        do {
            Bitmap image = capture(name);
            if (!image.sameAs(baseline)) return image;
            image.recycle();
            SystemClock.sleep(50);
        } while (SystemClock.uptimeMillis() < deadline);
        throw new AssertionError("No visible change for " + name);
    }

    private void checkActions(Bundle result) throws Exception {
        Bitmap baseline = capture("row-before");
        long start = SystemClock.uptimeMillis();
        rowTouch(start, MotionEvent.ACTION_DOWN, 120);
        SystemClock.sleep(android.view.ViewConfiguration.getLongPressTimeout() + 250);
        Bitmap held = awaitRowChange("row-menu", baseline);
        rowTouch(start, MotionEvent.ACTION_UP, 120);
        SystemClock.sleep(120);
        Bitmap lifted = capture("row-lift");
        if (!held.sameAs(lifted)) throw new AssertionError("Lift selected a context action");
        lifted.recycle();
        runOnMainSync(activity::onBackInvoked);
        SystemClock.sleep(200);
        Bitmap dismissed = awaitRowChange("row-dismiss", held);
        if (!baseline.sameAs(dismissed)) throw new AssertionError("Dismiss changed the chat list");
        baseline.recycle();
        held.recycle();
        dismissed.recycle();

        swipeRow(MotionEvent.ACTION_CANCEL);
        Bitmap cancelled = capture("row-cancel");
        swipeRow(MotionEvent.ACTION_UP);
        Bitmap open = capture("row-open");
        if (open.sameAs(cancelled)) throw new AssertionError("Swipe did not reveal actions");
        runOnMainSync(activity::onBackInvoked);
        SystemClock.sleep(200);
        Bitmap closed = capture("row-closed");
        if (!closed.sameAs(cancelled)) throw new AssertionError("Back did not restore the list");
        closed.recycle();

        swipeRow(MotionEvent.ACTION_UP);
        start = SystemClock.uptimeMillis();
        float x = viewportWidth / surface.getResources().getDisplayMetrics().density - 44;
        rowTouch(start, MotionEvent.ACTION_DOWN, x);
        rowTouch(start, MotionEvent.ACTION_UP, x);
        SystemClock.sleep(200);
        Bitmap updated = capture("row-updated");
        if (updated.sameAs(open) || updated.sameAs(cancelled))
            throw new AssertionError("Unread action did not update the list");
        updated.recycle();
        open.recycle();
        cancelled.recycle();
        result.putString("rowActions", "PASS");
    }

    private void checkScroll(Bundle result) throws Exception {
        runOnMainSync(() -> {
            viewportHeight = Math.round(320 * surface.getResources().getDisplayMetrics().density);
            ViewGroup.LayoutParams layout = surface.getLayoutParams();
            layout.height = viewportHeight;
            surface.setLayoutParams(layout);
        });
        SystemClock.sleep(450);
        swipe(290, 250, MotionEvent.ACTION_CANCEL);
        SystemClock.sleep(160);
        Bitmap cancelled = capture("scroll-cancel");
        SystemClock.sleep(320);
        Bitmap held = capture("scroll-held");
        if (!cancelled.sameAs(held)) throw new AssertionError("Cancel retained scroll momentum");
        held.recycle();
        swipe(210, 290, MotionEvent.ACTION_CANCEL);
        SystemClock.sleep(120);
        swipe(290, 250, MotionEvent.ACTION_UP);
        SystemClock.sleep(500);
        Bitmap released = capture("scroll-release");
        boolean motion = android.animation.ValueAnimator.areAnimatorsEnabled();
        if (cancelled.sameAs(released) == motion)
            throw new AssertionError("Unexpected scroll after release, motion=" + motion);
        cancelled.recycle();
        SystemClock.sleep(220);
        Bitmap settled = capture("scroll-settled");
        if (!released.sameAs(settled)) throw new AssertionError("Fling did not stop at the last chat");
        released.recycle();
        settled.recycle();
        result.putString("scroll", "PASS");
    }

    // Record primitive values only during the drag. The test thread serializes
    // them after cancellation, outside the measured interval.
    private class Drag implements Choreographer.FrameCallback {
        final CountDownLatch done = new CountDownLatch(1);
        final long[] vsync = new long[dragFrames];
        final long[] input = new long[dragFrames];
        final long[] expected = new long[dragFrames];
        final long[] deadline = new long[dragFrames];
        final long[] token = new long[dragFrames];
        int index;

        void post() {
            Choreographer.getInstance().postFrameCallback(this);
        }

        @Override public void doFrame(long time) {
            vsync[index] = time;
            float progress = 1 - Math.abs(index % 120 - 60) / 60f;
            input[index] = System.nanoTime();
            activity.onBackProgressed(.10f + .75f * progress);
            if (++index < dragFrames) post();
            else done.countDown();
        }
    }

    @android.annotation.TargetApi(33)
    private final class TimelineDrag extends Drag implements Choreographer.VsyncCallback {
        @Override void post() {
            Choreographer.getInstance().postVsyncCallback(this);
        }

        @Override public void onVsync(Choreographer.FrameData data) {
            Choreographer.FrameTimeline target = data.getPreferredFrameTimeline();
            token[index] = target.getVsyncId();
            deadline[index] = target.getDeadlineNanos();
            expected[index] = target.getExpectedPresentationTimeNanos();
            doFrame(data.getFrameTimeNanos());
        }
    }

    private void drag(Bundle result) throws Exception {
        if (dragFrames == 0) return;
        if (dragFrames < 120 || dragFrames > 3600) throw new IllegalArgumentException("dragFrames");
        Drag drag = android.os.Build.VERSION.SDK_INT >= 33 ? new TimelineDrag() : new Drag();
        runOnMainSync(() -> {
            activity.onBackStarted(0, false);
            drag.post();
        });
        if (!drag.done.await(10 + dragFrames / 10, TimeUnit.SECONDS))
            throw new AssertionError("Drag timed out");
        runOnMainSync(activity::onBackCancelled);
        SystemClock.sleep(500);
        result.putLong("dragStartNs", drag.vsync[0]);
        result.putLong("dragInputNs", drag.input[0]);
        result.putLong("dragEndNs", drag.vsync[dragFrames - 1]);
        try (java.io.BufferedWriter out = new java.io.BufferedWriter(new java.io.OutputStreamWriter(
                activity.openFileOutput("callbacks.csv", 0), java.nio.charset.StandardCharsets.US_ASCII))) {
            out.write("index,vsync_ns,input_ns,vsync_id,deadline_ns,expected_ns\n");
            for (int i = 0; i < dragFrames; i++) {
                out.write(i + "," + drag.vsync[i] + "," + drag.input[i] + "," + drag.token[i]
                        + "," + drag.deadline[i] + "," + drag.expected[i] + "\n");
            }
        }
        result.putInt("callbackCount", dragFrames);
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        try {
            activity = (TelemojiActivity) startActivitySync(new Intent(getTargetContext(),
                    TelemojiActivity.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            waitForIdleSync();
            runOnMainSync(() -> {
                activity.setRequestedOrientation(ActivityInfo.SCREEN_ORIENTATION_PORTRAIT);
                findSurface(activity.getWindow().getDecorView());
            });
            if (surface == null) throw new AssertionError("No chat surface");
            for (int attempt = 0; attempt < 12; ++attempt) {
                SystemClock.sleep(attempt == 0 ? 800 : 200);
                runOnMainSync(() -> {
                    viewportWidth = surface.getWidth();
                    viewportHeight = surface.getHeight();
                });
                if (viewportWidth > 0 && viewportHeight > viewportWidth) break;
            }
            if (viewportWidth <= 0 || viewportHeight <= viewportWidth)
                throw new AssertionError("NavigationTest requires a portrait viewport, got "
                        + viewportWidth + "x" + viewportHeight);
            Bitmap list = frame("list");
            runOnMainSync(() -> {
                long time = SystemClock.uptimeMillis();
                float density = surface.getResources().getDisplayMetrics().density;
                for (int action : new int[]{MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP}) {
                    MotionEvent event = MotionEvent.obtain(time, time, action, 120 * density, 199 * density, 0);
                    try {
                        surface.dispatchTouchEvent(event);
                    } finally {
                        event.recycle();
                    }
                }
            });
            SystemClock.sleep(500);
            Bitmap thread = frame("thread");
            if (thread.sameAs(list)) throw new AssertionError("Conversation never opened");
            result.putLong("firstBackNs", System.nanoTime());
            runOnMainSync(() -> activity.onBackStarted(0, false));
            // Measure at integral physical offsets on odd-width displays too.
            int width = viewportWidth;
            float half = (width / 2) / (float) width;
            runOnMainSync(() -> activity.onBackProgressed((width / 4) / (float) width));
            SystemClock.sleep(160);
            frame("source");
            runOnMainSync(() -> activity.onBackProgressed(half));
            SystemClock.sleep(180);
            Bitmap preview = frame("preview");
            if (android.animation.ValueAnimator.areAnimatorsEnabled() &&
                    (preview.sameAs(list) || preview.sameAs(thread)))
                throw new AssertionError("No intermediate frame");
            runOnMainSync(activity::onBackCancelled);
            SystemClock.sleep(500);
            if (!frame("cancel").sameAs(thread)) throw new AssertionError("Cancel changed the toolbar");
            if (warmTrials < 0 || warmTrials > 50) throw new IllegalArgumentException("warmTrials");
            for (int i = 0; i < warmTrials; i++) {
                String key = "warm" + i + "Ns";
                runOnMainSync(() -> {
                    result.putLong(key, System.nanoTime());
                    activity.onBackStarted(0, false);
                    activity.onBackProgressed(half);
                });
                SystemClock.sleep(160);
                if (i + 1 == warmTrials) frame("warm");
                runOnMainSync(activity::onBackCancelled);
                SystemClock.sleep(500);
            }
            drag(result);
            runOnMainSync(() -> activity.onBackStarted(0, false));
            // Exercise eviction and compare against an independent fresh draw.
            runOnMainSync(() -> activity.onTrimMemory(android.content.ComponentCallbacks2.TRIM_MEMORY_RUNNING_LOW));
            runOnMainSync(() -> activity.onBackProgressed(half));
            SystemClock.sleep(180);
            frame("reference");
            if (dragFrames > 0) {
                runOnMainSync(activity::onBackCancelled);
                // Allow settling and the two-second idle deadline to elapse.
                SystemClock.sleep(2700);
                runOnMainSync(() -> {
                    result.putLong("expiredInputNs", System.nanoTime());
                    activity.onBackStarted(0, false);
                    activity.onBackProgressed(half);
                });
                SystemClock.sleep(250);
                frame("expired");
            }
            runOnMainSync(() -> activity.onBackProgressed(.6f));
            runOnMainSync(activity::onBackInvoked);
            SystemClock.sleep(500);
            if (!frame("commit").sameAs(list)) throw new AssertionError("Did not return to chats");
            if (testVoiceDenied) checkVoiceDenied(result);
            if (testSheets) checkSheets(result);
            if (testAttachments) checkAttachments(result);
            if (testActions) checkActions(result);
            if (testScroll) {
                if (testActions) SystemClock.sleep(3000); // Let the unread toast expire.
                checkScroll(result);
            }
            if (testMusic) {
                PlaybackProbe.check(activity);
                result.putString("music", "PASS");
            }
            // Detach the surface so the host releases its GPU objects and reports timings.
            runOnMainSync(() -> surface.setVisibility(View.INVISIBLE));
            waitForIdleSync();
            result.putInt("differingPixels", differingPixels);
            result.putBoolean("motion", android.animation.ValueAnimator.areAnimatorsEnabled());
            if (org.guikits.mobile.DisplayFrames.profiling())
                result.putInt("profilePid", android.os.Process.myPid());
            result.putString("navigation", "PASS");
            finish(Activity.RESULT_OK, result);
        } catch (Exception | AssertionError error) {
            result.putString("failure", error.toString());
            finish(Activity.RESULT_CANCELED, result);
        }
    }
}
