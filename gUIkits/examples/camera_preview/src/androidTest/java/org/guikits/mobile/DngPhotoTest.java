package org.guikits.mobile;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.util.Arrays;

// A synthetic byte sequence exercises transport, not sensor encoding.
public final class DngPhotoTest {
    public static DngPhoto check() throws IOException {
        byte[] bytes = new byte[131073];
        for (int i = 0; i < bytes.length; ++i) bytes[i] = (byte) (i * 17);
        DngPhoto.Encoder encoder = new DngPhoto.Encoder(bytes.length);
        encoder.write(bytes);
        try { encoder.write(0); throw new AssertionError("overflow"); }
        catch (IOException expected) {}
        DngPhoto photo = encoder.finish(4, 2, 90, 12345);
        try { encoder.write(1); throw new AssertionError("write after finish"); }
        catch (IOException expected) {}
        if (!photo.data().isReadOnly() || !photo.data().isDirect() || photo.size() != bytes.length ||
                photo.timestampUs != 12345 || photo.rotation != 90) throw new AssertionError("metadata");
        photo.data().position(13);
        try {
            photo.writeTo(new OutputStream() {
                public void write(int value) throws IOException { throw new IOException("full"); }
            });
            throw new AssertionError("ignored I/O error");
        } catch (IOException expected) {}
        ByteArrayOutputStream result = new ByteArrayOutputStream();
        photo.writeTo(result);
        if (!Arrays.equals(bytes, result.toByteArray())) throw new AssertionError("corrupt original");
        return photo;
    }
}
