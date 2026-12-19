package org.guikits.mobile;

import android.annotation.SuppressLint;
import android.graphics.ImageFormat;
import android.hardware.camera2.*;
import android.hardware.camera2.params.DynamicRangeProfiles;
import android.hardware.camera2.params.OutputConfiguration;
import android.hardware.camera2.params.SessionConfiguration;
import android.hardware.camera2.params.StreamConfigurationMap;
import android.media.Image;
import android.media.ImageReader;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.util.Size;
import java.util.ArrayList;
import java.util.Collections;
import java.util.EnumMap;
import java.util.List;

// One camera and one output per session. All methods and callbacks run on owner.
public final class CameraOutputs implements AutoCloseable {
    public enum Format { JPEG, P010_HLG, P010_HDR10, RAW_SENSOR }

    public interface Sink {
        // Borrowed until return. Copy or encode synchronously if the data must survive.
        void onImage(Format format, Image image);
        // RAW is single shot. The sensor plane and its matching result are
        // borrowed together. Write the DNG before this callback returns.
        default void onRaw(RawPhoto photo) { onImage(Format.RAW_SENSOR, photo.image); }
        void onFailure(String reason);
        // Device release is asynchronous, including cancellation during open.
        default void onClosed() {}
    }

    private final Handler owner;
    private final Sink sink;
    private final Format format;
    private final boolean repeat;
    private final int rotation;
    private ImageReader reader;
    private CameraDevice device;
    private CameraCaptureSession session;
    private CameraCharacteristics metadata;
    private TotalCaptureResult rawResult;
    private Image rawImage;
    private boolean closed;
    private final Runnable timeout = () -> fail("Camera timed out");

    // A passive snapshot of advertised single outputs. No device open
    // or permission prompt. Runtime creation must validate the profile again.
    public static final class Capabilities {
        public final String id;
        public final Integer facing, sensorOrientation;
        public final Boolean flash;
        public final Float maxDigitalZoom;
        public final boolean yuvPreview;
        private final EnumMap<Format, List<Size>> outputs = new EnumMap<>(Format.class);

        private Capabilities(String name, CameraCharacteristics c) {
            id = name;
            facing = c.get(CameraCharacteristics.LENS_FACING);
            sensorOrientation = c.get(CameraCharacteristics.SENSOR_ORIENTATION);
            flash = c.get(CameraCharacteristics.FLASH_INFO_AVAILABLE);
            maxDigitalZoom = c.get(CameraCharacteristics.SCALER_AVAILABLE_MAX_DIGITAL_ZOOM);
            StreamConfigurationMap map = c.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
            yuvPreview = map != null && map.isOutputSupportedFor(ImageFormat.YUV_420_888);
            for (Format format : Format.values()) {
                Size[] sizes = advertised(c, format);
                List<Size> copy = new ArrayList<>();
                if (sizes != null) Collections.addAll(copy, sizes);
                outputs.put(format, Collections.unmodifiableList(copy));
            }
        }

        public List<Size> sizes(Format format) { return outputs.get(format); }

        public Size select(Format format, int maxWidth, int maxHeight) {
            return largest(sizes(format), maxWidth, maxHeight);
        }
    }

    public static List<Capabilities> inspect(CameraManager manager) throws CameraAccessException {
        List<Capabilities> cameras = new ArrayList<>();
        for (String id : manager.getCameraIdList())
            cameras.add(new Capabilities(id, manager.getCameraCharacteristics(id)));
        return Collections.unmodifiableList(cameras);
    }

    private static Size[] advertised(CameraCharacteristics metadata, Format format) {
        StreamConfigurationMap map = metadata.get(CameraCharacteristics.SCALER_STREAM_CONFIGURATION_MAP);
        if (map == null) return null;
        if (format == Format.RAW_SENSOR) {
            int[] capabilities = metadata.get(CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES);
            if (capabilities != null) {
                for (int value : capabilities)
                    if (value == CameraCharacteristics.REQUEST_AVAILABLE_CAPABILITIES_RAW)
                        return map.getOutputSizes(ImageFormat.RAW_SENSOR);
            }
            return null;
        }
        if (format != Format.JPEG) {
            if (Build.VERSION.SDK_INT < 33) return null;
            DynamicRangeProfiles ranges = metadata.get(CameraCharacteristics.REQUEST_AVAILABLE_DYNAMIC_RANGE_PROFILES);
            if (ranges == null || !ranges.getSupportedProfiles().contains(profile(format))) return null;
        }
        return map.getOutputSizes(pixelFormat(format));
    }

    public static Size select(CameraCharacteristics metadata, Format format, int maxWidth, int maxHeight) {
        Size[] sizes = advertised(metadata, format);
        return sizes == null ? null : largest(java.util.Arrays.asList(sizes), maxWidth, maxHeight);
    }

    private static Size largest(List<Size> sizes, int maxWidth, int maxHeight) {
        Size best = null;
        for (Size size : sizes) {
            int w = size.getWidth(), h = size.getHeight();
            if (w <= 0 || h <= 0 || w > maxWidth || h > maxHeight) continue;
            if (best == null || (long) w * h > (long) best.getWidth() * best.getHeight()) best = size;
        }
        return best;
    }

    private static int pixelFormat(Format f) {
        if (f == Format.RAW_SENSOR) return ImageFormat.RAW_SENSOR;
        return f == Format.JPEG ? ImageFormat.JPEG : ImageFormat.YCBCR_P010;
    }

    private static long profile(Format f) {
        return f == Format.P010_HLG ? DynamicRangeProfiles.HLG10 : DynamicRangeProfiles.HDR10;
    }

    private CameraOutputs(Handler owner, Sink sink, Format format, boolean repeat, int rotation) {
        this.owner = owner;
        this.sink = sink;
        this.format = format;
        this.repeat = repeat;
        this.rotation = rotation;
    }

    // The host checks CAMERA permission and owns lifecycle cancellation.
    @SuppressLint("MissingPermission")
    public static CameraOutputs open(CameraManager manager, String id, Handler owner, Format format,
            int width, int height, int jpegRotation, boolean continuous, Sink sink) throws CameraAccessException {
        if (Looper.myLooper() != owner.getLooper() || Looper.myLooper() == Looper.getMainLooper())
            throw new IllegalStateException("Use the camera worker");
        if (continuous && (format == Format.JPEG || format == Format.RAW_SENSOR))
            throw new IllegalArgumentException(format + " is single shot");
        CameraCharacteristics metadata = manager.getCameraCharacteristics(id);
        Size size = select(metadata, format, width, height);
        if (size == null) throw new UnsupportedOperationException("Camera does not offer " + format);
        CameraOutputs output = new CameraOutputs(owner, sink, format, continuous, jpegRotation);
        try {
            output.metadata = metadata;
            output.reader = ImageReader.newInstance(size.getWidth(), size.getHeight(),
                    pixelFormat(format), format == Format.RAW_SENSOR ? 1 : 3);
            output.reader.setOnImageAvailableListener(output::receive, owner);
            owner.postDelayed(output.timeout, 8000);
            manager.openCamera(id, output.callbacks, owner);
            return output;
        } catch (CameraAccessException | RuntimeException error) {
            output.close();
            throw error;
        }
    }

    private final CameraDevice.StateCallback callbacks = new CameraDevice.StateCallback() {
        @Override public void onClosed(CameraDevice camera) {
            if (!closed) fail("Camera closed unexpectedly");
            sink.onClosed();
        }
        @Override public void onOpened(CameraDevice camera) {
            if (closed) { camera.close(); return; }
            device = camera;
            try {
                if (format == Format.JPEG || format == Format.RAW_SENSOR) {
                    camera.createCaptureSession(Collections.singletonList(reader.getSurface()), configured, owner);
                } else if (Build.VERSION.SDK_INT >= 33) {
                    OutputConfiguration output = new OutputConfiguration(reader.getSurface());
                    output.setDynamicRangeProfile(profile(format));
                    camera.createCaptureSession(new SessionConfiguration(SessionConfiguration.SESSION_REGULAR,
                            Collections.singletonList(output), owner::post, configured));
                }
            } catch (CameraAccessException | RuntimeException error) { fail(error.toString()); }
        }
        @Override public void onDisconnected(CameraDevice camera) {
            camera.close();
            fail("Camera disconnected");
        }
        @Override public void onError(CameraDevice camera, int error) {
            camera.close();
            fail("Camera error " + error);
        }
    };

    private final CameraCaptureSession.StateCallback configured = new CameraCaptureSession.StateCallback() {
        @Override public void onConfigured(CameraCaptureSession ready) {
            if (closed) { ready.close(); return; }
            session = ready;
            try {
                CaptureRequest.Builder builder = device.createCaptureRequest(
                        format == Format.JPEG || format == Format.RAW_SENSOR
                        ? CameraDevice.TEMPLATE_STILL_CAPTURE : CameraDevice.TEMPLATE_RECORD);
                builder.addTarget(reader.getSurface());
                if (format == Format.JPEG) builder.set(CaptureRequest.JPEG_ORIENTATION, rotation);
                CameraCaptureSession.CaptureCallback result = new CameraCaptureSession.CaptureCallback() {
                    @Override public void onCaptureCompleted(CameraCaptureSession s, CaptureRequest r,
                            TotalCaptureResult metadata) {
                        if (closed || format != Format.RAW_SENSOR) return;
                        rawResult = metadata;
                        deliverRaw();
                    }
                    @Override public void onCaptureFailed(CameraCaptureSession s, CaptureRequest r, CaptureFailure f) {
                        fail("Capture failed " + f.getReason());
                    }
                };
                if (repeat) ready.setRepeatingRequest(builder.build(), result, owner);
                else ready.capture(builder.build(), result, owner);
            } catch (CameraAccessException | RuntimeException error) { fail(error.toString()); }
        }
        @Override public void onConfigureFailed(CameraCaptureSession rejected) {
            rejected.close();
            fail("Camera rejected " + format);
        }
    };

    // A single request can complete in either order. Keep the timeout
    // armed until both halves arrive. A late close releases either half.
    private void deliverRaw() {
        if (rawImage == null || rawResult == null) return;
        Long timestamp = rawResult.get(CaptureResult.SENSOR_TIMESTAMP);
        if (timestamp == null || timestamp.longValue() != rawImage.getTimestamp()) {
            fail("RAW metadata timestamp mismatch");
            return;
        }
        owner.removeCallbacks(timeout);
        try {
            sink.onRaw(new RawPhoto(rawImage, metadata, rawResult, rotation));
        } catch (RuntimeException error) {
            fail(error.toString());
            return;
        }
        close();
    }

    private void receive(ImageReader source) {
        if (closed) return;
        if (format == Format.RAW_SENSOR) {
            if (rawImage != null) return;
            try {
                rawImage = source.acquireNextImage();
                if (rawImage != null && rawImage.getFormat() != ImageFormat.RAW_SENSOR)
                    throw new IllegalStateException("Unexpected RAW format");
                deliverRaw();
            } catch (RuntimeException error) { fail(error.toString()); }
            return;
        }
        try (Image image = source.acquireLatestImage()) {
            if (image == null) return;
            if (image.getFormat() != pixelFormat(format)) throw new IllegalStateException("Unexpected format");
            owner.removeCallbacks(timeout);
            sink.onImage(format, image);
            if (repeat && !closed) owner.postDelayed(timeout, 2000);
        } catch (RuntimeException error) {
            fail(error.toString());
            return;
        }
        if (!repeat) close();
    }

    private void fail(String error) {
        if (closed) return;
        close();
        sink.onFailure(error);
    }

    @Override public void close() {
        if (Looper.myLooper() != owner.getLooper()) throw new IllegalStateException("Use the camera worker");
        if (closed) return;
        closed = true;
        owner.removeCallbacks(timeout);
        if (session != null) session.close();
        if (device != null) device.close();
        if (rawImage != null) { rawImage.close(); rawImage = null; }
        rawResult = null;
        if (reader != null) reader.close();
    }
}
