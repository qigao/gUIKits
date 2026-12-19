package org.guikits.preview;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import org.guikits.mobile.Rgb16Png;

// Camera-owned buffers cannot survive the Image callback. Keep just the
// sensor words and numerical calibration, independent of preview and DNG.
final class RawNegative {
    private final ByteBuffer pixels;
    private final int width, height, red, white, angle;
    private final int[] black;
    private final float[] gains, matrix;

    private static native boolean develop(ByteBuffer pixels, int width, int height, int red, int white,
            int[] black, float[] gains, float[] matrix, int angle, float[] edits, int first,
            int rows, ByteBuffer output);

    RawNegative(ByteBuffer input, int stride, int width, int height, int red, int white,
                int[] black, float[] gains, float[] matrix, int angle) {
        if (width < 2 || height < 2 || width > 16384 || height > 16384 ||
                (long) width * height > 16 * 1024 * 1024 || stride < width * 2 ||
                (long) (height - 1) * stride + width * 2 > input.remaining() ||
                ((width | height | stride) & 1) != 0 || angle % 90 != 0)
            throw new IllegalArgumentException("Invalid sensor layout");
        this.width = width;
        this.height = height;
        this.red = red;
        this.white = white;
        this.angle = angle;
        this.black = black.clone();
        this.gains = gains.clone();
        this.matrix = matrix.clone();
        ByteBuffer src = input.slice();
        pixels = ByteBuffer.allocateDirect(width * height * 2);
        for (int row = 0; row < height; ++row) {
            src.limit(row * stride + width * 2);
            src.position(row * stride);
            pixels.put(src);
        }
        pixels.flip();
    }

    void writePng(OutputStream out, float[] edits) throws IOException {
        boolean swap = angle % 180 != 0;
        Rgb16Png.write(out, swap ? height : width, swap ? width : height, (dst, first, count) ->
                develop(pixels, width, height, red, white, black, gains, matrix, angle,
                        edits, first, count, dst));
    }
}
