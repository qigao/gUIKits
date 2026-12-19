package org.guikits.preview;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.Bitmap;
import android.graphics.Color;
import android.widget.CheckBox;
import android.widget.TextView;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.SeekBar;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import org.guikits.mobile.DngPhoto;
import org.guikits.mobile.DngPhotoTest;

// Standalone test APK. No hardware access, user files or external picker.
public final class RawEditorTest extends Instrumentation {
    private PreviewActivity host;
    private ImageView image;
    private volatile Throwable failure;

    // Allow a host-side compositor check to sample each synthetic output.
    private boolean inspectDisplay;
    @Override public void onCreate(Bundle args) {
        inspectDisplay = args != null && "true".equals(args.getString("inspectDisplay"));
        start();
    }

    private void ui(Runnable action) {
        runOnMainSync(() -> {
            try { action.run(); }
            catch (Throwable error) { failure = error; }
        });
        if (failure != null) throw new AssertionError(failure);
    }

    private static <T extends View> T find(View root, Class<T> type, String name) {
        if (type.isInstance(root) && (name == null || name.contentEquals(root instanceof Button
                ? ((Button) root).getText() : root.getContentDescription()))) return type.cast(root);
        if (root instanceof ViewGroup group) {
            for (int i = 0; i < group.getChildCount(); ++i) {
                T hit = find(group.getChildAt(i), type, name);
                if (hit != null) return hit;
            }
        }
        return null;
    }

    private static boolean displays(View root, String mode) {
        if (root instanceof TextView label && label.getText().toString().contains(mode)) return true;
        if (root instanceof ViewGroup group)
            for (int i = 0; i < group.getChildCount(); ++i)
                if (displays(group.getChildAt(i), mode)) return true;
        return false;
    }

    private void expectMode(String mode) {
        long end = SystemClock.elapsedRealtime() + 4000;
        String[] output = {null};
        while (SystemClock.elapsedRealtime() < end) {
            ui(() -> {
                PreviewPanel panel = find(host.getWindow().getDecorView(), PreviewPanel.class, null);
                String status = panel.status.getText().toString();
                if (image.isShown() || !status.contains(mode)) return;
                output[0] = status.substring(status.lastIndexOf('\n') + 1);
            });
            if (output[0] != null) {
                Bundle state = new Bundle();
                state.putString("stream", "PASS " + output[0] + "\n");
                sendStatus(0, state);
                if (inspectDisplay) SystemClock.sleep(1300);
                return;
            }
            SystemClock.sleep(20);
        }
        throw new AssertionError("missing output " + mode);
    }

    private void charts() {
        View decor = host.getWindow().getDecorView();
        ui(() -> {
            image = find(decor, ImageView.class, null);
            PreviewLayoutTest.check(host);
            find(decor, Button.class, "HLG chart").performClick();
        });
        expectMode("HLG chart  /");
        ui(() -> find(decor, CheckBox.class, "Tone map HDR to SDR").performClick());
        expectMode("HLG chart  /  SDR tone map");
        ui(() -> find(decor, Button.class, "PQ chart").performClick());
        expectMode("PQ chart  /  SDR tone map");
        ui(() -> find(decor, CheckBox.class, "Tone map HDR to SDR").performClick());
        expectMode("PQ chart  /");
        ui(() -> find(decor, Button.class, "Stop").performClick());
    }

    private void checkPreview(DngPhoto file) throws Exception {
        ByteBuffer sensor = ByteBuffer.allocateDirect(16).order(ByteOrder.LITTLE_ENDIAN);
        for (int i = 0; i < 8; ++i) sensor.putShort((short) 256);
        sensor.rewind();
        ByteBuffer rgb = ByteBuffer.allocateDirect(12);
        float[] gains = {1, 1, 1};
        if (!RawThumbnail.sample(sensor, 8, 4, 2, 0, 1024, new int[4], gains, 2, rgb))
            throw new AssertionError("Bayer sample");
        RawNegative full = new RawNegative(sensor, 8, 4, 2, 0, 1024, new int[4],
                gains, new float[]{1,0,0, 0,1,0, 0,0,1}, 90);
        RawThumbnail linear = new RawThumbnail(rgb, 2, 1, 90, gains, null, full);
        RawPngTest.check(file, full);
        Bitmap pixels = linear.develop(new float[4]);
        if (pixels.getWidth() != 1 || pixels.getHeight() != 2 ||
                Color.red(pixels.getPixel(0, 0)) != 137) throw new AssertionError("SDR fallback");
        View panel = host.editor.panel;
        ui(() -> host.editor.show(file, linear));
        expectMode("GPU");
        boolean[] hlg = {false};
        ui(() -> hlg[0] = displays(host.getWindow().getDecorView(), "HLG 10-bit"));
        if (hlg[0]) {
            ui(() -> find(panel, CheckBox.class, "HDR").performClick());
            expectMode("GPU · SDR");
            ui(() -> find(panel, CheckBox.class, "HDR").performClick());
            expectMode("GPU · HLG 10-bit");
        }
        ui(() -> {
            SeekBar exposure = find(panel, SeekBar.class, "Exposure");
            for (int i = 0; i < 10; ++i)
                exposure.onKeyDown(android.view.KeyEvent.KEYCODE_DPAD_RIGHT,
                        new android.view.KeyEvent(0, android.view.KeyEvent.KEYCODE_DPAD_RIGHT));
            if (exposure.getProgress() <= 30) throw new AssertionError("exposure control");
        });
        ui(() -> {
            for (String tool : new String[]{"Highlights", "Shadows", "Warmth"}) {
                find(panel, Button.class, tool + " +0").performClick();
                SeekBar bar = find(panel, SeekBar.class, tool);
                bar.onKeyDown(android.view.KeyEvent.KEYCODE_DPAD_LEFT,
                        new android.view.KeyEvent(0, android.view.KeyEvent.KEYCODE_DPAD_LEFT));
                if (bar.getProgress() >= 20) throw new AssertionError(tool);
            }
            find(panel, Button.class, "Reset").performClick();
            if (find(panel, SeekBar.class, "Exposure").getProgress() != 30)
                throw new AssertionError("reset");
        });
        expectMode("GPU");
        IntentFilter filter = new IntentFilter(Intent.ACTION_CREATE_DOCUMENT);
        filter.addCategory(Intent.CATEGORY_OPENABLE);
        filter.addDataType("image/x-adobe-dng");
        filter.addDataType("image/png");
        ActivityMonitor picker = addMonitor(filter, new ActivityResult(Activity.RESULT_CANCELED, null), true);
        ui(() -> find(panel, Button.class, "Save PNG").performClick());
        waitForIdleSync();
        ui(() -> {
            if (!find(panel, Button.class, "Save PNG").isEnabled())
                throw new AssertionError("missing PNG retry");
            find(panel, Button.class, "Save original DNG").performClick();
        });
        waitForIdleSync();
        if (picker.getHits() != 2) throw new AssertionError("picker not requested");
        removeMonitor(picker);
        ui(() -> {
            if (!panel.isShown() || image.getDrawable() != null ||
                    !find(panel, Button.class, "Save original DNG").isEnabled())
                throw new AssertionError("missing retry or stale image");
            host.editor.show(file, linear);
            find(panel, Button.class, "Clear").performClick();
        });
        SystemClock.sleep(150);
        ui(() -> {
            if (image.getDrawable() != null || panel.isShown()) throw new AssertionError("stale render");
        });
    }

    @Override public void onStart() {
        Bundle report = new Bundle();
        int code = Activity.RESULT_CANCELED;
        try {
            DngPhoto file = DngPhotoTest.check();
            host = (PreviewActivity) startActivitySync(new Intent(getTargetContext(), PreviewActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            waitForIdleSync();
            charts();
            checkPreview(file);
            report.putString("stream", "PASS 10 native viewport and font combinations, scrolling, DNG retry, RAW GPU adjustments, SDR fallback, rotation, reset, picker cancel and clear");
            code = Activity.RESULT_OK;
        } catch (Throwable error) {
            report.putString("stream", android.util.Log.getStackTraceString(error));
        } finally {
            if (host != null) runOnMainSync(host::finish);
            finish(code, report);
        }
    }
}
