package org.guikits.preview;

import android.graphics.Bitmap;
import android.graphics.Matrix;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CaptureResult;
import android.media.Image;
import android.view.Surface;
import java.nio.ByteBuffer;
import org.guikits.mobile.RawPhoto;

// Only the bounded linear thumbnail survives the callback. Rendering
// is serial so the output buffer can be reused after each Bitmap copy.
final class RawThumbnail {
    static native boolean sample(ByteBuffer pixels, int stride, int width, int height,
            int red, int white, int[] black, float[] gains, int step, ByteBuffer output);
    private static native boolean render(ByteBuffer rgb, int width, int height, float[] gains,
            float[] matrix, float ev, float warmth, float high, float low, ByteBuffer rgba);
    private static native long open(Surface surface, ByteBuffer rgb, int width, int height,
            float[] gains, float[] matrix, boolean hlg);
    private static native int adjust(long handle, int rotation, float ev, float warmth, float high, float low);

    private final ByteBuffer rgb;
    private ByteBuffer rgba;
    private final int width, height, rotation;
    private final float[] gains, correction;
    final boolean hasTransform;
    final RawNegative negative;

    RawThumbnail(ByteBuffer rgb, int width, int height, int rotation, float[] gains, float[] transform,
                 RawNegative negative) {
        this.negative = negative;
        this.rgb = rgb;
        this.width = width;
        this.height = height;
        this.rotation = rotation;
        this.gains = gains;
        hasTransform = transform != null;
        correction = hasTransform ? transform : new float[]{1, 0, 0, 0, 1, 0, 0, 0, 1};
    }

    // Camera2 supplies a transform for white-balanced sensor RGB. GLES
    // expects columns, whereas ColorSpaceTransform.copyElements uses rows.
    private static float[] cameraMatrix(CaptureResult result) {
        var transform = result.get(CaptureResult.COLOR_CORRECTION_TRANSFORM);
        if (transform == null) return null;
        float[] m = new float[9];
        for (int column = 0; column < 3; ++column) {
            for (int row = 0; row < 3; ++row) {
                float value = transform.getElement(column, row).floatValue();
                if (!(Math.abs(value) <= 64)) return null;
                m[column * 3 + row] = value;
            }
        }
        float determinant = m[0] * (m[4] * m[8] - m[7] * m[5])
                - m[3] * (m[1] * m[8] - m[7] * m[2]) + m[6] * (m[1] * m[5] - m[4] * m[2]);
        return Math.abs(determinant) > 1e-6f ? m : null;
    }

    static RawThumbnail from(RawPhoto shot) {
        Image image = shot.image;
        Image.Plane[] planes = image.getPlanes();
        if (planes.length != 1 || planes[0].getPixelStride() != 2) return null;
        int w = image.getWidth(), h = image.getHeight();
        Integer filter = shot.camera.get(CameraCharacteristics.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT);
        Integer white = shot.result.get(CaptureResult.SENSOR_DYNAMIC_WHITE_LEVEL);
        if (white == null) white = shot.camera.get(CameraCharacteristics.SENSOR_INFO_WHITE_LEVEL);
        var blackLevel = shot.camera.get(CameraCharacteristics.SENSOR_BLACK_LEVEL_PATTERN);
        if (filter == null || white == null || blackLevel == null) return null;
        int red = switch (filter) {
            case CameraCharacteristics.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_RGGB -> 0;
            case CameraCharacteristics.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_GRBG -> 1;
            case CameraCharacteristics.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_GBRG -> 2;
            case CameraCharacteristics.SENSOR_INFO_COLOR_FILTER_ARRANGEMENT_BGGR -> 3;
            default -> -1;
        };
        if (red < 0) return null;
        int[] black = new int[4];
        blackLevel.copyTo(black, 0);
        float[] dynamic = shot.result.get(CaptureResult.SENSOR_DYNAMIC_BLACK_LEVEL);
        if (dynamic != null && dynamic.length == 4)
            for (int i = 0; i < 4; ++i) black[i] = Math.round(dynamic[i]);
        float[] gains = {1, 1, 1};
        var neutral = shot.result.get(CaptureResult.SENSOR_NEUTRAL_COLOR_POINT);
        if (neutral != null && neutral.length == 3) {
            for (int i = 0; i < 3; ++i) {
                float gain = neutral[1].floatValue() / neutral[i].floatValue();
                if (gain > 0 && gain <= 64) gains[i] = gain;
            }
        }
        float[] matrix = cameraMatrix(shot.result);
        var wb = shot.result.get(CaptureResult.COLOR_CORRECTION_GAINS);
        if (matrix != null && wb != null) {
            float green = (wb.getGreenEven() + wb.getGreenOdd()) * 0.5f;
            if (green > 0 && green <= 64 && wb.getRed() > 0 && wb.getRed() <= 64 &&
                    wb.getBlue() > 0 && wb.getBlue() <= 64)
                gains = new float[]{wb.getRed(), green, wb.getBlue()};
        }
        int step = 2 * ((Math.max(w, h) + 2047) / 2048);
        ByteBuffer rgb = ByteBuffer.allocateDirect((w / step) * (h / step) * 6);
        if (!sample(planes[0].getBuffer().slice(), planes[0].getRowStride(), w, h,
                red, white, black, gains, step, rgb)) return null;
        RawNegative full = null;
        try {
            full = new RawNegative(planes[0].getBuffer().slice(), planes[0].getRowStride(),
                    w, h, red, white, black, gains,
                    matrix != null ? matrix : new float[]{1,0,0, 0,1,0, 0,0,1}, shot.rotation);
        } catch (OutOfMemoryError insufficientSpace) {
            // A second full-size allocation is optional. Keep DNG and preview usable.
        }
        return new RawThumbnail(rgb, w / step, h / step, shot.rotation, gains, matrix, full);
    }

    long attach(Surface target, boolean hlg) {
        return open(target, rgb, width, height, gains, correction, hlg);
    }

    int draw(long handle, float[] edits) {
        return adjust(handle, rotation, edits[0], edits[1], edits[2], edits[3]);
    }

    Bitmap develop(float[] edits) {
        if (rgba == null) rgba = ByteBuffer.allocateDirect(width * height * 4);
        rgba.clear();
        if (!render(rgb, width, height, gains, correction,
                edits[0], edits[1], edits[2], edits[3], rgba)) return null;
        Bitmap small = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        small.copyPixelsFromBuffer(rgba);
        if (rotation == 0) return small;
        Matrix matrix = new Matrix();
        matrix.postRotate(rotation);
        return Bitmap.createBitmap(small, 0, 0, width, height, matrix, true);
    }
}
