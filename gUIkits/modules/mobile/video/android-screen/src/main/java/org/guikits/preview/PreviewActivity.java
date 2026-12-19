package org.guikits.preview;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.net.Uri;
import android.provider.MediaStore;
import java.util.concurrent.Executors;
import java.util.concurrent.ExecutorService;
import org.guikits.mobile.DngPhoto;
import android.content.pm.PackageManager;
import java.io.IOException;
import java.io.OutputStream;
import org.guikits.mobile.RawPhoto;
import android.hardware.camera2.*;
import android.media.Image;
import android.os.*;
import android.util.Log;
import android.view.*;
import android.widget.*;
import java.nio.ByteBuffer;
import org.guikits.mobile.VideoBinding;
import org.guikits.mobile.LatestVideoFrame;
import org.guikits.mobile.CameraOutputs;
import org.guikits.mobile.CameraOutputs.Format;

public final class PreviewActivity extends Activity implements SurfaceHolder.Callback {
    static { System.loadLibrary("guikits_android_camera_preview"); }
    private static final int SDR = 1, JPEG = 2, HLG = 3, LIVE = 4, HLG_CHART = 5, PQ_CHART = 6, RAW = 7;
    // CameraScreen::Requirement bits. Only the C++ policy selects allowed modes.
    private static final int CAMERA = 1, CONTINUOUS = 2, VIDEO_LAYER = 4;
    private static native int requirements(int mode, boolean attachment);
    private static native int selectSize(int mode, int[] pairs);
    private static native boolean checkDng(ByteBuffer file, int width, int height, long timestamp);
    private static native long beginSession(boolean live);
    private static native void retireSession(long token);
    private static native void releaseSession(long token);
    private static native boolean acceptInput(long token);
    private static native void markSubmitted(long token);
    private static native int expireSession(long token);
    private static native boolean startCamera(String camera, long token);
    private static native void stopCamera(long token);
    private static native long openPreview(Surface window, long token, int rotation);
    private static native int present(long handle);
    private static native void closePreview(long handle);
    private static native long openHdr(Surface window, boolean pq, boolean allow);
    private static native void closeHdr(long handle);
    private static native int showChart(long handle, boolean pq);
    private static native int showHlg(long handle, int rotation, int width, int height,
            long timestamp, ByteBuffer first, int ys, ByteBuffer u, int us, ByteBuffer v, int vs);
    private static native int copyStill(boolean jpeg, int width, int height, long timestamp,
            ByteBuffer first, int ys, ByteBuffer u, int us, ByteBuffer v, int vs, ByteBuffer destination, boolean checkPrecision);

    // Keep the callback looper alive for late CameraDevice.onOpened after cancellation.
    private static final HandlerThread thread = new HandlerThread("Camera output");
    static { thread.start(); }
    private static final Handler owner = new Handler(thread.getLooper());
    private static final String TAG = "CameraPreviewCheck";
    private static final int SAVE_RAW = 42;
    private static final ExecutorService writer = Executors.newSingleThreadExecutor();
    private static final java.util.concurrent.atomic.AtomicBoolean writing =
            new java.util.concurrent.atomic.AtomicBoolean();
    private RawSave pendingSave;
    RawEditor editor;
    private TextView status;
    // PhotoScreen ABI. The native screen owns transitions and button text.
    private static final int TOGGLE = 0, SHUTTER = 1, USE = 2, CANCEL = 3,
            DECODED = 4, WRITE_FAILED = 5, SAVED = 6, RESET = 7;
    private static native int photoNext(int state, int event);
    private PhotoPanel panel;
    private int photoState;
    private Button preview;
    private Uri destination;
    private JpegPhoto reviewed;
    private Surface surface;
    private boolean resumed;
    private ImageView photo;
    private final VideoBinding video = new VideoBinding(this::releaseVideo);
    private final Handler main = new Handler(Looper.getMainLooper());
    private HlgStill still; // Video owner only.
    private long token; // UI owner only.
    private volatile boolean allowHlg;
    private volatile int generation = 1;
    private int permissionAction;
    private long handle, hdr; // Video owner only.
    private boolean rawHlg; // Requested output of the current RAW surface, video owner only.
    private int activeMode;
    private CheckBox forceSdr;
    private long camera; // Camera owner only.
    private CameraOutputs outputs;

    int dp(int value) { return Math.round(value * getResources().getDisplayMetrics().density); }
    private void selectMode(int mode) {
        if (mode == SDR && activeMode != 0) cancel("Stopped");
        else request(mode);
    }

    private boolean advance(int event) {
        int next = photoNext(photoState, event);
        if (next < 0) return false;
        photoState = next;
        panel.show(next);
        return true;
    }

    private void photoAction(int slot) {
        if (isFinishing() || !resumed || photoNext(photoState, slot) < 0) return;
        switch (slot) {
            case TOGGLE -> {
                if (activeMode != 0) cancel("Stopped");
                else request(SDR);
            }
            case SHUTTER -> request(JPEG);
            case USE -> attach();
            case CANCEL -> { if (advance(CANCEL)) finish(); }
        }
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        pendingSave = (RawSave) getLastNonConfigurationInstance();
        if ("org.guikits.mobile.CAPTURE_ATTACHMENT".equals(getIntent().getAction())) {
            destination = attachmentDestination(getIntent(), getPackageName(), getCallingPackage());
            if (destination == null) { finish(); return; }
        }
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        SurfaceView window = new SurfaceView(this);
        window.getHolder().addCallback(this);
        FrameLayout stage = new FrameLayout(this);
        stage.addView(window);
        photo = new ImageView(this);
        photo.setScaleType(ImageView.ScaleType.FIT_CENTER);
        photo.setBackgroundColor(0xff000000);
        photo.setVisibility(View.GONE);
        stage.addView(photo);
        if (destination != null) {
            panel = new PhotoPanel(this, stage, this::photoAction);
            status = panel.status;
            setContentView(panel);
            return;
        }
        PreviewPanel root = new PreviewPanel(this, stage);
        status = root.status;
        preview = root.button(PreviewPanel.PREVIEW);
        int[] modes = {SDR, JPEG, HLG, RAW, LIVE, HLG_CHART, PQ_CHART};
        for (int i = 0; i < modes.length; ++i) {
            int mode = modes[i];
            root.button(PreviewPanel.PREVIEW + i).setOnClickListener(v -> selectMode(mode));
        }
        forceSdr = (CheckBox) root.parts[PreviewPanel.TONE_MAP];
        forceSdr.setOnCheckedChangeListener((button, value) -> {
            if (activeMode == HLG && surface != null) {
                int id = generation;
                Surface target = surface;
                allowHlg = allowHdr(HLG);
                video.post(id, () -> {
                    if (still != null) displayStill(id, target, allowHlg);
                });
            } else if (activeMode == LIVE) {
                allowHlg = allowHdr(LIVE);
                video.post(generation, () -> {
                    if (hdr != 0) { closeHdr(hdr); hdr = 0; }
                });
            } else if (activeMode == HLG_CHART || activeMode == PQ_CHART) request(activeMode);
        });
        editor = new RawEditor(this, photo, root, () -> cancel("Stopped"));
        setContentView(root);
    }

    private void request(int mode) {
        int plan = requirements(mode, destination != null);
        if (plan == 0 || isFinishing()) return;
        if (destination != null && photoNext(photoState, mode == JPEG ? SHUTTER : TOGGLE) < 0) return;
        boolean chart = (plan & CAMERA) == 0;
        if (!chart && checkSelfPermission(Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            permissionAction = mode;
            requestPermissions(new String[]{Manifest.permission.CAMERA}, 1);
            return;
        }
        if (!resumed || surface == null) { permissionAction = mode; return; }
        boolean switching = token != 0;
        if (destination != null) {
            if (!beginPhoto(mode)) return;
        } else {
            cancel(chart ? "Rendering chart…" : "Opening camera…");
            activeMode = mode;
            preview.setText(mode == JPEG || mode == HLG || mode == RAW ? "Clear" : "Stop");
        }
        int id = generation;
        Surface target = surface;
        boolean allow = allowHdr(mode);
        allowHlg = allow;
        if ((plan & VIDEO_LAYER) != 0) video.bind(id);
        if (chart) {
            video.post(id, () -> {
                hdr = openHdr(target, mode == PQ_CHART, allow);
                if (hdr == 0) { finishTest(id, "Unable to create video surface"); return; }
                report(id, mode == PQ_CHART ? "PQ chart" : "HLG chart", showChart(hdr, mode == PQ_CHART));
            });
            return;
        }
        acquire(id, mode, target, switching ? SystemClock.uptimeMillis() + 800 : 0);
    }

    private void acquire(int id, int mode, Surface target, long waitUntil) {
        if (generation != id || !resumed || target != surface) return;
        long lease = beginSession((requirements(mode, destination != null) & CONTINUOUS) != 0);
        if (lease == 0) {
            // A switch within this screen may have an earlier close in flight.
            if (SystemClock.uptimeMillis() < waitUntil)
                main.postDelayed(() -> acquire(id, mode, target, waitUntil), 32);
            else cancel("Camera busy. Try again.");
            return;
        }
        token = lease;
        int degrees = getWindowManager().getDefaultDisplay().getRotation() * 90;
        owner.post(() -> start(id, mode, target, degrees, lease));
        main.postDelayed(() -> watchdog(id, lease), 250);
    }

    private void watchdog(int id, long lease) {
        if (generation != id || token != lease) return;
        switch (expireSession(lease)) {
            case 1 -> cancel("No camera frame received");
            case 2 -> cancel("Camera stream stopped");
            case 3 -> cancel("Display stopped updating");
            default -> main.postDelayed(() -> watchdog(id, lease), 250);
        }
    }

    private void cameraClosed(int id, long lease) {
        main.post(() -> { if (id == generation && token == lease) token = 0; });
    }

    private boolean allowHdr(int mode) {
        if (forceSdr == null || forceSdr.isChecked()) return false;
        Display display = getWindowManager().getDefaultDisplay();
        if (mode != PQ_CHART) return supportsHlg();
        int profile = Display.HdrCapabilities.HDR_TYPE_HDR10;
        for (int type : display.getHdrCapabilities().getSupportedHdrTypes()) {
            if (type == profile) return true;
        }
        return false;
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] grants) {
        super.onRequestPermissionsResult(code, permissions, grants);
        if (code != 1) return;
        if (grants.length == 0 || grants[0] != PackageManager.PERMISSION_GRANTED) {
            permissionAction = 0;
            status.setText("Camera access denied");
        } else resumeRequest();
    }
    private void resumeRequest() {
        if (resumed && surface != null && permissionAction != 0 &&
                checkSelfPermission(Manifest.permission.CAMERA) == PackageManager.PERMISSION_GRANTED) {
            int mode = permissionAction;
            permissionAction = 0;
            request(mode);
        }
    }

    private void start(int id, int mode, Surface target, int displayRotation, long lease) {
        boolean delegated = false;
        try {
            if (generation != id) return;
            CameraManager manager = getSystemService(CameraManager.class);
            for (CameraOutputs.Capabilities device : CameraOutputs.inspect(manager)) {
                if (generation != id) return;
                if (!Integer.valueOf(CameraCharacteristics.LENS_FACING_BACK).equals(device.facing)
                        || device.sensorOrientation == null) continue;
                int angle = (device.sensorOrientation - displayRotation + 360) % 360;
                if (mode == SDR) {
                    if (!device.yuvPreview) continue;
                    if (!startCamera(device.id, lease)) { finishTest(id, "Preview unavailable"); return; }
                    delegated = true;
                    camera = lease;
                    video.post(id, () -> {
                        handle = openPreview(target, lease, angle);
                        if (handle == 0) { finishTest(id, "Preview unavailable"); return; }
                        draw(id, true);
                    });
                    return;
                }
                Format format = mode == JPEG ? Format.JPEG :
                        mode == RAW ? Format.RAW_SENSOR : Format.P010_HLG;
                var sizes = device.sizes(format);
                int[] pairs = new int[sizes.size() * 2];
                for (int i = 0; i < sizes.size(); ++i) {
                    pairs[2 * i] = sizes.get(i).getWidth();
                    pairs[2 * i + 1] = sizes.get(i).getHeight();
                }
                int selected = selectSize(mode, pairs);
                if (selected < 0) continue;
                android.util.Size size = sizes.get(selected);
                LiveStream live = mode == LIVE ? new LiveStream(id, lease, target, angle,
                        size.getWidth(), size.getHeight()) : null;
                if (generation != id) return;
                outputs = CameraOutputs.open(manager, device.id, owner, format, size.getWidth(),
                        size.getHeight(), angle, live != null, new CameraOutputs.Sink() {
                    public void onClosed() {
                        releaseSession(lease);
                        cameraClosed(id, lease);
                    }
                    public void onFailure(String error) { finishTest(id, error); }
                    public void onRaw(RawPhoto photo) {
                        if (generation == id) captureRaw(id, lease, photo);
                    }
                    public void onImage(Format f, Image image) {
                        if (generation != id) return;
                        if (live != null) live.input(image);
                        else captureStill(id, lease, f, image, angle, target);
                    }
                });
                delegated = true;
                return;
            }
            finishTest(id, mode == RAW ? "Rear RAW unavailable within 16 MP" : "No compatible rear camera");
        } catch (CameraAccessException | RuntimeException error) {
            finishTest(id, error.toString());
        } finally {
            if (!delegated) releaseSession(lease);
        }
    }

    private final class LiveStream {
        private final int id, angle, w, h;
        private final long lease;
        private final Surface target;
        private final LatestVideoFrame frames;

        LiveStream(int id, long lease, Surface target, int angle, int w, int h) {
            this.id = id;
            this.lease = lease;
            this.target = target;
            this.angle = angle;
            this.w = w;
            this.h = h;
            frames = new LatestVideoFrame(w * h * 3);
        }

        void input(Image image) {
            if (w != image.getWidth() || h != image.getHeight())
                throw new IllegalStateException("Camera extent changed");
            copy(image, false, frames.writable(), false);
            if (acceptInput(lease) && frames.publish(image.getTimestamp() / 1000)) video.post(id, this::render);
        }

        private void render() {
            ByteBuffer frame = frames.take();
            if (frame == null || generation != id) return;
            boolean first = hdr == 0;
            if (first) hdr = openHdr(target, false, allowHlg);
            if (hdr == 0) { finishTest(id, "Unable to create video surface"); return; }
            ByteBuffer uv = frame.duplicate();
            uv.position(w * h * 2);
            int result = showHlg(hdr, angle, w, h, frames.timestampUs(), frame, w * 2, uv.slice(), w * 2, null, 0);
            if (result != 0) markSubmitted(lease);
            if (first || result == 0) report(id, "Live HLG", result);
        }
    }

    private void report(int id, String input, int output) {
        if (output == 0) { finishTest(id, "Presentation failed"); return; }
        String label = input + "  /  " + (output == 1 ? "SDR tone map" :
                output == 2 ? "BT.2020 HLG 10-bit" : "BT.2020 PQ 10-bit");
        Log.i(TAG, label);
        runOnUiThread(() -> {
            if (id != generation) return;
            photo.setVisibility(View.GONE);
            status.setText(label);
        });
    }

    private static final class HlgStill {
        final ByteBuffer y, uv;
        final int width, height, rotation;
        final long timestamp;
        final String label;

        HlgStill(ByteBuffer packed, int width, int height, int angle, long us, int bytes) {
            int offset = width * height * 2;
            ByteBuffer planes = packed.duplicate();
            planes.limit(offset);
            y = planes.slice();
            planes.clear();
            planes.position(offset);
            uv = planes.slice();
            this.width = width;
            this.height = height;
            rotation = angle;
            timestamp = us;
            label = "HLG still " + width + " × " + height + (bytes < 0 ? " (precision inconclusive)" : "");
        }
    }

    private static int copy(Image image, boolean jpeg, ByteBuffer packed, boolean checkPrecision) {
        Image.Plane[] p = image.getPlanes();
        if (p.length != (jpeg ? 1 : 3) || (!jpeg && (p[0].getPixelStride() != 2 ||
                p[1].getPixelStride() != 4 || p[2].getPixelStride() != 4)))
            throw new IllegalStateException("Invalid camera planes");
        int bytes = copyStill(jpeg, image.getWidth(), image.getHeight(), image.getTimestamp() / 1000,
                p[0].getBuffer().slice(), jpeg ? 0 : p[0].getRowStride(),
                jpeg ? null : p[1].getBuffer().slice(), jpeg ? 0 : p[1].getRowStride(),
                jpeg ? null : p[2].getBuffer().slice(), jpeg ? 0 : p[2].getRowStride(), packed, checkPrecision);
        if (bytes == 0) throw new IllegalStateException("Invalid camera data");
        return bytes;
    }

    boolean supportsHlg() {
        Display display = getWindowManager().getDefaultDisplay();
        for (int type : display.getHdrCapabilities().getSupportedHdrTypes())
            if (type == Display.HdrCapabilities.HDR_TYPE_HLG) return true;
        return false;
    }

    boolean bindRaw(boolean available) {
        video.revoke();
        if (available) video.bind(generation);
        return !forceSdr.isChecked() && supportsHlg();
    }

    void drawRaw(RawThumbnail source, float[] edits, boolean hlg,
                 java.util.function.IntConsumer result) {
        Surface target = surface;
        int id = generation;
        if (target == null) { result.accept(0); return; }
        video.post(id, () -> {
            if (hdr != 0 && rawHlg != hlg) { closeHdr(hdr); hdr = 0; }
            if (hdr == 0) {
                rawHlg = hlg;
                hdr = source.attach(target, hlg);
            }
            int output = hdr == 0 ? 0 : source.draw(hdr, edits);
            if (output == 0) releaseVideo();
            main.post(() -> { if (generation == id) result.accept(output); });
        });
    }

    private void captureRaw(int id, long lease, RawPhoto shot) {
        if (!acceptInput(lease)) return;
        retireSession(lease);
        DngPhoto original;
        try {
            int pixels = Math.multiplyExact(shot.image.getWidth(), shot.image.getHeight());
            if (pixels <= 0 || pixels > 16 * 1024 * 1024) throw new IOException("RAW over budget");
            original = shot.retainDng(pixels * 2 + 2 * 1024 * 1024);
        } catch (IOException error) { finishTest(id, "DNG encoding failed"); return; }
        if (!checkDng(original.data(), original.width, original.height, original.timestampUs)) {
            finishTest(id, "Invalid DNG output");
            return;
        }
        if (generation != id) return;
        RawThumbnail thumbnail = RawThumbnail.from(shot);
        runOnUiThread(() -> {
            if (generation != id) return;
            editor.show(original, thumbnail);
        });
    }

    // Only the requested export can cross the picker pause. Never retain
    // a camera, thumbnail or view in a configuration change or saved state.
    @Override public Object onRetainNonConfigurationInstance() { return pendingSave; }

    void saveRaw(RawSave job) {
        if (pendingSave != null || !resumed) return;
        if (writing.get()) { status.setText("Previous save in progress"); return; }
        Intent picker = new Intent(Intent.ACTION_CREATE_DOCUMENT)
                .addCategory(Intent.CATEGORY_OPENABLE)
                .setType(job.png ? "image/png" : "image/x-adobe-dng")
                .putExtra(Intent.EXTRA_TITLE, "Camera-" + System.currentTimeMillis() + (job.png ? ".png" : ".dng"));
        pendingSave = job;
        try { startActivityForResult(picker, SAVE_RAW); }
        catch (android.content.ActivityNotFoundException | SecurityException error) {
            pendingSave = null;
            status.setText("Document picker unavailable");
        }
    }

    private void retrySave(RawSave job, String reason) {
        // The picker can pause and destroy the surface. Offer the original
        // again without reviving the previous image or camera session.
        if (job == null || activeMode != 0 && activeMode != RAW) {
            if (activeMode == 0) status.setText(reason);
            return;
        }
        activeMode = RAW;
        photo.setImageDrawable(null);
        editor.retry(job);
        status.setText(reason + " · Original retained\nSave again or clear");
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != SAVE_RAW) return;
        RawSave job = pendingSave;
        pendingSave = null;
        Uri uri = data == null ? null : data.getData();
        if (result != RESULT_OK || uri == null) {
            retrySave(job, "Save cancelled");
            return;
        }
        if (job == null || !"content".equals(uri.getScheme())) {
            retrySave(job, "Original or destination unavailable");
            return;
        }
        int id = generation;
        if (!writing.compareAndSet(false, true)) {
            retrySave(job, "Save busy");
            return;
        }
        status.setText(job.png ? "Developing 16-bit PNG…" : "Saving original DNG…");
        var resolver = getApplicationContext().getContentResolver();
        var host = new java.lang.ref.WeakReference<>(this);
        writer.execute(() -> {
            boolean success = false;
            try (OutputStream output = resolver.openOutputStream(uri, "w")) {
                if (output == null) throw new IOException("Unavailable destination");
                job.writeTo(output);
                success = true;
            } catch (IOException | RuntimeException error) { success = false; }
            finally { writing.set(false); }
            boolean saved = success;
            new Handler(Looper.getMainLooper()).post(() -> {
                PreviewActivity activity = host.get();
                if (activity == null || activity.isDestroyed() || id != activity.generation) return;
                if (saved) activity.status.setText(job.png ? "16-bit PNG saved" : "Original DNG saved");
                else activity.retrySave(job, job.png ? "Could not save PNG" : "Could not save DNG");
            });
        });
    }

    private void captureStill(int id, long lease, Format format, Image image, int angle, Surface target) {
        boolean jpeg = format == Format.JPEG;
        int w = image.getWidth(), h = image.getHeight();
        long us = image.getTimestamp() / 1000;
        int size = jpeg ? image.getPlanes()[0].getBuffer().remaining() : w * h * 3;
        ByteBuffer packed = ByteBuffer.allocateDirect(size);
        int bytes = copy(image, jpeg, packed, true);
        if (!acceptInput(lease)) return;
        retireSession(lease);
        if (jpeg) {
            owner.post(() -> { if (generation == id) showJpeg(id, packed, angle); });
        } else {
            video.post(id, () -> {
                still = new HlgStill(packed, w, h, angle, us, bytes);
                displayStill(id, target, allowHlg);
            });
        }
    }

    private void displayStill(int id, Surface target, boolean allow) {
        if (generation != id) return;
        if (hdr != 0) closeHdr(hdr);
        hdr = openHdr(target, false, allow);
        if (hdr == 0) { finishTest(id, "Unable to create HLG surface"); return; }
        HlgStill f = still;
        int stride = f.width * 2;
        int result = showHlg(hdr, f.rotation, f.width, f.height, f.timestamp,
                f.y, stride, f.uv, stride, null, 0);
        report(id, f.label, result);
    }

    private void showJpeg(int id, ByteBuffer packed, int angle) {
        try {
            JpegPhoto result = JpegPhoto.decode(packed, angle);
            runOnUiThread(() -> { if (generation == id) review(result); });
        } catch (IOException | RuntimeException error) {
            finishTest(id, "JPEG decode failed");
        }
    }

    boolean beginPhoto(int mode) {
        if (destination == null || !resumed || isFinishing() ||
                (mode != JPEG && mode != SDR) || !advance(mode == JPEG ? SHUTTER : TOGGLE)) return false;
        releaseContent(mode == JPEG ? "Taking photo…" : "Opening camera…");
        activeMode = mode;
        return true;
    }

    void review(JpegPhoto result) {
        if (!resumed || isFinishing() || (destination != null && !advance(DECODED))) return;
        photo.setImageBitmap(result.display);
        photo.setVisibility(View.VISIBLE);
        String message = "JPEG still " + result.display.getWidth() + " × " + result.display.getHeight();
        status.setText(message);
        Log.i(TAG, message);
        if (destination != null) reviewed = result;
    }

    static Uri attachmentDestination(Intent intent, String owner, String caller) {
        if (!owner.equals(caller)) return null;
        Uri output = intent.getParcelableExtra(MediaStore.EXTRA_OUTPUT);
        if (output == null || !"content".equals(output.getScheme()) ||
                !(owner + ".guikits.attachments").equals(output.getAuthority())) return null;
        var parts = output.getPathSegments();
        if (parts.size() != 3 || !"attachments".equals(parts.get(0)) ||
                !"Camera.jpg".equals(parts.get(2))) return null;
        try {
            return java.util.UUID.fromString(parts.get(1)).toString().equals(parts.get(1)) ? output : null;
        } catch (IllegalArgumentException invalid) { return null; }
    }

    private void attach() {
        if (destination == null || reviewed == null || !resumed || !advance(USE)) return;
        int id = generation;
        JpegPhoto selected = reviewed;
        Uri target = destination;
        status.setText("Adding photo…");
        writer.execute(() -> {
            if (generation != id) return;
            try (OutputStream out = getContentResolver().openOutputStream(target, "wt")) {
                if (out == null) throw new IOException("No attachment destination");
                selected.writeTo(out);
            } catch (IOException | RuntimeException error) {
                main.post(() -> {
                    if (generation != id) return;
                    if (!advance(WRITE_FAILED)) return;
                    status.setText("Could not attach. Try again or cancel.");
                });
                return;
            }
            main.post(() -> {
                if (generation != id || !resumed || isFinishing()) return;
                if (!advance(SAVED)) return;
                setResult(RESULT_OK);
                finish();
            });
        });
    }

    private void draw(int id, boolean first) {
        if (generation != id || handle == 0) return;
        int result = present(handle);
        if (result < 0) { finishTest(id, "Preview interrupted"); return; }
        if (first && result > 0) runOnUiThread(() -> {
            if (id != generation) return;
            photo.setVisibility(View.GONE);
            status.setText("Live   /   SDR");
            Log.i(TAG, "Live SDR");
        });
        video.postDelayed(id, () -> draw(id, first && result == 0), 16);
    }

    private void finishTest(int id, String message) {
        Log.i(TAG, message);
        runOnUiThread(() -> { if (generation == id) cancel(message); });
    }
    private void releaseVideo() {
        still = null;
        if (handle != 0) { closePreview(handle); handle = 0; }
        if (hdr != 0) { closeHdr(hdr); hdr = 0; }
    }

    private void cancel(String message) {
        if (panel != null) advance(RESET);
        releaseContent(message);
    }

    private void releaseContent(String message) {
        ++generation;
        activeMode = 0;
        reviewed = null;
        if (photo == null) return;
        if (editor != null) editor.clear();
        photo.setImageDrawable(null);
        photo.setVisibility(View.VISIBLE);
        if (preview != null) preview.setText("Preview");
        status.setText(message);
        video.revoke();
        if (token != 0) retireSession(token);
        token = 0;
        owner.post(() -> {
            if (outputs != null) { outputs.close(); outputs = null; }
            if (camera != 0) { stopCamera(camera); camera = 0; }
        });
    }

    @Override public void surfaceCreated(SurfaceHolder holder) { surface = holder.getSurface(); resumeRequest(); }
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int w, int h) {
        if (editor != null && w > 0 && h > 0) editor.resize();
    }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        surface = null;
        cancel("Stopped");
        video.detach();
    }
    @Override public void onStop() { permissionAction = 0; super.onStop(); }
    @Override public void onDestroy() { video.destroy(); super.onDestroy(); }
    @Override public void onResume() { super.onResume(); resumed = true; resumeRequest(); }
    @Override public void onPause() { resumed = false; cancel("Stopped"); super.onPause(); }
}
