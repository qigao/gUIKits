package org.guikits.mobile;

import java.io.DataOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;
import java.util.zip.CRC32;
import java.util.zip.Deflater;
import java.util.zip.DeflaterOutputStream;

// Non-interlaced RGB16 with the sRGB transfer and primaries. Each render
// request starts at byte zero and writes tightly packed big-endian rows.
public final class Rgb16Png {
    private Rgb16Png() {}

    public interface Rows {
        boolean render(ByteBuffer destination, int firstRow, int count);
    }

    private static void chunk(DataOutputStream out, int type, byte[] data, int start, int size)
            throws IOException {
        CRC32 crc = new CRC32();
        out.writeInt(size);
        out.writeInt(type);
        for (int shift = 24; shift >= 0; shift -= 8) crc.update(type >>> shift);
        out.write(data, start, size);
        crc.update(data, start, size);
        out.writeInt((int) crc.getValue());
    }

    // Leave the destination open. Only one band and one filtered scanline
    // are resident, even on a full-resolution export.
    public static void write(OutputStream destination, int width, int height, Rows source)
            throws IOException {
        if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
            throw new IllegalArgumentException("Invalid PNG extent");
        int stride = width * 6;
        int band = Math.min(height, Math.min(32, 1048576 / stride));
        ByteBuffer pixels = ByteBuffer.allocateDirect(band * stride);
        byte[] row = new byte[stride + 1];
        DataOutputStream out = new DataOutputStream(destination);
        out.writeLong(0x89504e470d0a1a0aL);
        byte[] ihdr = ByteBuffer.allocate(13).putInt(width).putInt(height)
                .put((byte) 16).put((byte) 2).array();
        chunk(out, 0x49484452, ihdr, 0, ihdr.length);
        chunk(out, 0x73524742, new byte[]{0}, 0, 1);
        OutputStream idat = new OutputStream() {
            @Override public void write(byte[] b, int offset, int count) throws IOException {
                chunk(out, 0x49444154, b, offset, count);
            }
            @Override public void write(int value) throws IOException {
                write(new byte[]{(byte) value}, 0, 1);
            }
        };
        Deflater compressor = new Deflater(Deflater.BEST_SPEED);
        try {
            DeflaterOutputStream z = new DeflaterOutputStream(idat, compressor, 65536);
            for (int first = 0; first < height; first += band) {
                int count = Math.min(band, height - first);
                pixels.clear();
                if (!source.render(pixels, first, count)) throw new IOException("RAW render failed");
                pixels.rewind();
                for (int i = 0; i < count; ++i) {
                    pixels.get(row, 1, stride);
                    row[0] = 1; // Sub filter, six bytes per pixel.
                    for (int j = stride; j > 6; --j) row[j] -= row[j - 6];
                    z.write(row);
                }
            }
            z.finish();
        } finally { compressor.end(); }
        chunk(out, 0x49454e44, row, 0, 0);
        out.flush();
    }
}
