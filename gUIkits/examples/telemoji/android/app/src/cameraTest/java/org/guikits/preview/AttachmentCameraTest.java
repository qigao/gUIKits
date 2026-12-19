package org.guikits.preview;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.os.Bundle;
import android.os.SystemClock;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.nio.ByteBuffer;
import java.nio.file.Files;
import java.util.Arrays;
import java.util.UUID;
import org.guikits.mobile.CameraProbe;
import org.guikits.telemoji.TelemojiActivity;

// Test the private screen from a real chat host. A separate result code
// bypasses message creation. No camera permission or sensor input is used.
public final class AttachmentCameraTest extends Instrumentation {
    private TelemojiActivity host;
    private PreviewActivity camera;
    private volatile Throwable failure;

    @Override public void onCreate(Bundle arguments) { start(); }

    private void ui(Runnable action) {
        runOnMainSync(() -> {
            try { action.run(); } catch (Throwable error) { failure = error; }
        });
        if (failure != null) throw new AssertionError(failure);
    }

    private static Button button(View root, String label) {
        if (root instanceof Button b && label.contentEquals(b.getText())) return b;
        if (root instanceof ViewGroup group) {
            for (int n = 0; n < group.getChildCount(); ++n) {
                Button hit = button(group.getChildAt(n), label);
                if (hit != null) return hit;
            }
        }
        return null;
    }

    private boolean shown(String label) {
        Button target = button(camera.getWindow().getDecorView(), label);
        return target != null && target.isShown();
    }

    private void click(String label) {
        Button target = button(camera.getWindow().getDecorView(), label);
        if (target == null || !target.isShown() || !target.isEnabled())
            throw new AssertionError("Expected " + label);
        target.performClick();
    }

    private void open(File output) {
        String screen = PreviewActivity.class.getName();
        Intent intent = CameraProbe.intent(host, output, screen);
        if (PreviewActivity.attachmentDestination(intent, host.getPackageName(), "other") != null)
            throw new AssertionError("foreign caller accepted");
        ActivityMonitor monitor = addMonitor(screen, null, false);
        ui(() -> host.startActivityForResult(intent, 804));
        camera = (PreviewActivity) waitForMonitorWithTimeout(monitor, 5000);
        if (camera == null) throw new AssertionError("no camera screen");
        waitForIdleSync();
        ui(() -> {
            View root = camera.getWindow().getDecorView();
            if (button(root, "RAW") != null || button(root, "Take photo") == null ||
                    shown("Use photo")) throw new AssertionError("wrong route");
        });
    }

    private void returned() {
        for (int i = 0; i < 150; ++i) {
            waitForIdleSync();
            if (camera.isDestroyed() && host.hasWindowFocus()) return;
            SystemClock.sleep(30);
        }
        throw new AssertionError("chat did not resume");
    }

    private void capture(JpegPhoto photo) {
        if (!camera.beginPhoto(2) || camera.beginPhoto(2)) throw new AssertionError("duplicate shutter");
        camera.review(photo);
        if (button(camera.getWindow().getDecorView(), "Retake") == null)
            throw new AssertionError("missing retake");
    }

    // Exercise native measurement at multiple safe-area sizes without
    // rotating the phone, changing system settings or opening a camera.
    private void layout(int width, int height, boolean side, float fontScale) {
        var config = new android.content.res.Configuration(camera.getResources().getConfiguration());
        config.fontScale = fontScale;
        var context = camera.createConfigurationContext(config);
        View stage = new View(context);
        PhotoPanel panel = new PhotoPanel(context, stage, event -> { throw new AssertionError(); });
        int left = camera.dp(19), top = camera.dp(21);
        int right = camera.dp(11), bottom = camera.dp(15);
        panel.setPadding(left, top, right, bottom);
        int w = camera.dp(width) + left + right, h = camera.dp(height) + top + bottom;
        android.graphics.Rect original = null;
        for (int state : new int[]{0, 3, 4}) {
            panel.show(state);
            panel.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            panel.layout(0, 0, w, h);
            android.graphics.Rect rect = new android.graphics.Rect();
            stage.getHitRect(rect);
            if (rect.isEmpty() || (original != null && !original.equals(rect)))
                throw new AssertionError("preview moved " + rect);
            original = rect;
            int controls = 0, primary = 0;
            for (int i = 0; i < panel.getChildCount(); i++) {
                View view = panel.getChildAt(i);
                if (view.getVisibility() == View.GONE) continue;
                if (view.getLeft() < left || view.getTop() < top || view.getRight() > w - right ||
                        view.getBottom() > h - bottom) throw new AssertionError("outside safe area");
                if (!(view instanceof Button button)) continue;
                controls++;
                // Draw only the button background into a scratch bitmap.
                Bitmap fill = Bitmap.createBitmap(button.getWidth(), button.getHeight(), Bitmap.Config.ARGB_8888);
                button.getBackground().setBounds(0, 0, fill.getWidth(), fill.getHeight());
                button.getBackground().draw(new android.graphics.Canvas(fill));
                int color = fill.getPixel(fill.getWidth() / 2, fill.getHeight() / 2);
                fill.recycle();
                if (color == 0xffaaf1ce) {
                    primary++;
                    if (!(state == 0 ? "Take photo" : "Use photo").contentEquals(button.getText()))
                        throw new AssertionError("wrong primary action");
                }
                if ((side ? button.getLeft() < rect.right : button.getTop() < rect.bottom) ||
                        button.getHeight() < camera.dp(48) - 1 || button.getWidth() < camera.dp(48) - 1 ||
                        button.getLayout() == null || button.getLayout().getEllipsisCount(0) != 0 ||
                        button.isEnabled() != (state != 4))
                    throw new AssertionError("control layout " + button.getText() + " at " + width);
            }
            if (primary != (state == 4 ? 0 : 1)) throw new AssertionError("primary count " + primary);
            if (controls != (state == 0 ? 3 : 4)) throw new AssertionError("control count");
        }
    }

    private void exercise(File file) throws Exception {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        Bitmap sample = Bitmap.createBitmap(80, 48, Bitmap.Config.ARGB_8888);
        sample.eraseColor(0xff209676);
        if (!sample.compress(Bitmap.CompressFormat.JPEG, 91, bytes)) throw new AssertionError("fixture");
        byte[] encoded = bytes.toByteArray();
        JpegPhoto photo = JpegPhoto.decode(ByteBuffer.wrap(encoded), 90);
        if (photo.display.getHeight() != 80) throw new AssertionError("rotation");
        open(file);
        ui(() -> {
            if (camera.editor != null) throw new AssertionError("RAW editor mounted in chat");
            for (float scale : new float[]{1f, 1.6f}) {
                layout(280, 480, false, scale);
                layout(412, 812, false, scale);
                layout(844, 390, true, scale);
                layout(768, 1024, false, scale);
            }
            capture(photo);
            capture(photo);
            click("Clear");
            camera.review(photo); // late completion after clear
            if (shown("Use photo"))
                throw new AssertionError("stale review");
            capture(photo);
            click("Cancel");
        });
        returned();
        if (file.exists()) throw new AssertionError("cancel wrote file");
        open(file);
        if (!file.mkdir()) throw new AssertionError("cannot simulate write failure");
        ui(() -> {
            capture(photo);
            click("Use photo");
        });
        for (int n = 0; n < 100; n++) {
            boolean[] ready = {false};
            ui(() -> ready[0] = shown("Use photo") &&
                    button(camera.getWindow().getDecorView(), "Use photo").isEnabled());
            if (ready[0]) break;
            SystemClock.sleep(20);
        }
        if (!file.delete()) throw new AssertionError("cannot release blocked target");
        ui(() -> {
            if (file.exists()) throw new AssertionError("unconfirmed write");
            click("Use photo");
            Button confirm = button(camera.getWindow().getDecorView(), "Use photo");
            if (confirm.isEnabled()) throw new AssertionError("duplicate commit enabled");
            confirm.performClick();
        });
        returned();
        if (!Arrays.equals(encoded, Files.readAllBytes(file.toPath()))) throw new AssertionError("bytes");
        File thumb = new File(CameraProbe.thumbnail(file));
        if (thumb.length() == 0) throw new AssertionError("thumbnail");
    }

    @Override public void onStart() {
        Bundle result = new Bundle();
        int status = Activity.RESULT_CANCELED;
        File dir = new File(getTargetContext().getCacheDir(), "guikits-attachments/" + UUID.randomUUID());
        try {
            if (!dir.mkdirs()) throw new AssertionError("fixture directory");
            host = (TelemojiActivity) startActivitySync(new Intent(getTargetContext(), TelemojiActivity.class)
                    .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
            exercise(new File(dir, "Camera.jpg"));
            result.putString("stream", "PASS Telemoji host, narrow, portrait, landscape, tablet, 100/160% fonts, safe insets, primary colors, private camera, retake, stale frame, cancel, write retry, single commit, JPEG bytes and thumbnail");
            status = Activity.RESULT_OK;
        } catch (Throwable error) {
            result.putString("stream", android.util.Log.getStackTraceString(error));
        } finally {
            if (camera != null && !camera.isDestroyed()) runOnMainSync(camera::finish);
            if (host != null) runOnMainSync(host::finish);
            new File(dir, ".thumb.png").delete();
            new File(dir, "Camera.jpg").delete();
            dir.delete();
            finish(status, result);
        }
    }
}
