package org.guikits.mobile;

import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;

// Immutable snapshot. No Image, Activity or camera session survives encoding.
public final class DngPhoto {
    public final int width, height, rotation;
    public final long timestampUs;
    private final ByteBuffer file;

    private DngPhoto(ByteBuffer encoded, int width, int height, int rotation, long us) {
        file = encoded.asReadOnlyBuffer();
        this.width = width;
        this.height = height;
        this.rotation = rotation;
        timestampUs = us;
    }

    public int size() { return file.remaining(); }
    public ByteBuffer data() { return file.asReadOnlyBuffer(); }

    // Every attempt has an independent cursor. The caller owns the stream.
    public void writeTo(OutputStream destination) throws IOException {
        ByteBuffer source = data();
        byte[] chunk = new byte[Math.min(65536, size())];
        while (source.hasRemaining()) {
            int count = Math.min(chunk.length, source.remaining());
            source.get(chunk, 0, count);
            destination.write(chunk, 0, count);
        }
    }

    static final class Encoder extends OutputStream {
        private ByteBuffer buffer;

        Encoder(int budget) {
            if (budget < 1 || budget > 128 * 1024 * 1024)
                throw new IllegalArgumentException("Invalid DNG budget");
            buffer = ByteBuffer.allocateDirect(budget);
        }

        private void require(int count) throws IOException {
            if (buffer == null || count < 0 || count > buffer.remaining())
                throw new IOException("DNG buffer unavailable or full");
        }

        @Override public void write(int value) throws IOException {
            require(1);
            buffer.put((byte) value);
        }

        @Override public void write(byte[] data, int offset, int count) throws IOException {
            require(count);
            buffer.put(data, offset, count);
        }

        DngPhoto finish(int width, int height, int rotation, long us) throws IOException {
            require(0);
            if (buffer.position() == 0) throw new IOException("Empty DNG");
            buffer.flip();
            DngPhoto result = new DngPhoto(buffer.slice(), width, height, rotation, us);
            buffer = null;
            return result;
        }
    }
}
