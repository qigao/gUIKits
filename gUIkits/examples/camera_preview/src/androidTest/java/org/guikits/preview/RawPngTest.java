package org.guikits.preview;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.os.SystemClock;
import android.util.Log;
import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.zip.CRC32;
import java.util.zip.InflaterInputStream;
import org.guikits.mobile.DngPhoto;
import org.guikits.mobile.Rgb16Png;

final class RawPngTest {
    static void check(DngPhoto file, RawNegative small) throws IOException {
        ByteArrayOutputStream out = new ByteArrayOutputStream();
        float[] edits = {-2, 0, 0, 0};
        RawSave job = new RawSave(file, small, edits);
        edits[0] = 2; // A late change must not affect a pending save.
        job.writeTo(out);
        byte[] bytes = out.toByteArray();
        Bitmap decoded = BitmapFactory.decodeByteArray(bytes, 0, bytes.length);
        if (decoded == null || decoded.getWidth() != 2 || decoded.getHeight() != 4 ||
                Math.abs(Color.red(decoded.getPixel(0, 0)) - 71) > 1)
            throw new AssertionError("PNG edit snapshot or rotation");
        try {
            Rgb16Png.write(out, 2, 2, (dst, first, count) -> false);
            throw new AssertionError("failed render accepted");
        } catch (IOException expected) {}

        // A padded 12.5 MP gray gradient. Use the last sample of every row
        // and leave no trailing padding after the final row.
        final int width = 4080, height = 3072, stride = width * 2 + 16;
        ByteBuffer line = ByteBuffer.allocate(stride).order(ByteOrder.LITTLE_ENDIAN);
        for (int x = 0; x < width; ++x) line.putShort((short) (x / 4));
        ByteBuffer input = ByteBuffer.allocateDirect(height * stride);
        for (int y = 0; y < height; ++y) input.put(line.array());
        input.flip();
        input.limit(input.limit() - 16);
        long start = SystemClock.elapsedRealtime();
        RawNegative original = new RawNegative(input, stride, width, height, 2, 1023, new int[4],
                new float[]{1,1,1}, new float[]{1,0,0, 0,1,0, 0,0,1}, 90);
        out.reset();
        original.writePng(out, new float[4]);
        long elapsed = SystemClock.elapsedRealtime() - start;
        bytes = out.toByteArray();
        verify(bytes, height, width);
        BitmapFactory.Options options = new BitmapFactory.Options();
        options.inSampleSize = 8;
        decoded = BitmapFactory.decodeByteArray(bytes, 0, bytes.length, options);
        if (decoded == null || decoded.getWidth() != height / 8 || decoded.getHeight() != width / 8 ||
                Color.red(decoded.getPixel(0, 0)) > 20 ||
                Color.red(decoded.getPixel(0, decoded.getHeight() - 1)) < 220)
            throw new AssertionError("large rotated PNG");
        Log.i("RawPngCheck", "PASS 4080x3072 to 3072x4080 RGB16 PNG in " + elapsed + " ms");
    }

    private static void verify(byte[] png, int w, int h) throws IOException {
        DataInputStream in = new DataInputStream(new ByteArrayInputStream(png));
        if (in.readLong() != 0x89504e470d0a1a0aL) throw new AssertionError("signature");
        ByteArrayOutputStream compressed = new ByteArrayOutputStream();
        boolean header = false, srgb = false;
        while (true) {
            int count = in.readInt();
            int type = in.readInt();
            byte[] chunk = new byte[count];
            in.readFully(chunk);
            CRC32 crc = new CRC32();
            crc.update(png, png.length - in.available() - count - 4, count + 4);
            if ((int) crc.getValue() != in.readInt()) throw new AssertionError("CRC");
            if (type == 0x49484452) {
                ByteBuffer b = ByteBuffer.wrap(chunk);
                header = b.getInt() == w && b.getInt() == h && b.get() == 16 && b.get() == 2;
            }
            if (type == 0x73524742) srgb = true;
            if (type == 0x49444154) compressed.write(chunk);
            if (type == 0x49454e44) break;
        }
        if (!header || !srgb || in.available() != 0) throw new AssertionError("PNG metadata");
        try (DataInputStream scanlines = new DataInputStream(new InflaterInputStream(
                new ByteArrayInputStream(compressed.toByteArray())))) {
            byte[] row = new byte[1 + 6 * w];
            boolean precision = false;
            for (int i = 0; i < h; ++i) {
                scanlines.readFully(row);
                if (row[0] != 1) throw new AssertionError("PNG filter");
                precision |= row[1] != row[2];
            }
            if (!precision || scanlines.read() != -1) throw new AssertionError("scanline precision");
        }
    }
}
