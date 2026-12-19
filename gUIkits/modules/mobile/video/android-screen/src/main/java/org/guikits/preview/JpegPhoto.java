package org.guikits.preview;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Matrix;
import android.media.ExifInterface;
import java.io.ByteArrayInputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.nio.ByteBuffer;

// The visual review can rotate the decoded bitmap. Attaching always
// transfers the original JPEG, with its metadata and no second encode.
final class JpegPhoto {
    private final byte[] encoded;
    final Bitmap display;

    private JpegPhoto(byte[] data, Bitmap image) {
        encoded = data;
        display = image;
    }

    void writeTo(OutputStream out) throws IOException { out.write(encoded); }

    static JpegPhoto decode(ByteBuffer packed, int angle) throws IOException {
        if (packed.remaining() < 4 || packed.remaining() > 32 * 1024 * 1024)
            throw new IOException("Invalid JPEG length");
        byte[] data = new byte[packed.remaining()];
        packed.duplicate().get(data);
        BitmapFactory.Options bounds = new BitmapFactory.Options();
        bounds.inJustDecodeBounds = true;
        BitmapFactory.decodeByteArray(data, 0, data.length, bounds);
        if (!"image/jpeg".equals(bounds.outMimeType) || bounds.outHeight < 1 || bounds.outWidth < 1 ||
                Math.max(bounds.outWidth, bounds.outHeight) > 1920 ||
                Math.min(bounds.outWidth, bounds.outHeight) > 1080)
            throw new IOException("Unsupported JPEG dimensions");
        Bitmap decoded = BitmapFactory.decodeByteArray(data, 0, data.length);
        if (decoded == null) throw new IOException("JPEG decode failed");
        // Camera2 may rotate pixels directly or encode rotation in EXIF.
        int orientation = ExifInterface.ORIENTATION_UNDEFINED;
        try {
            ExifInterface exif = new ExifInterface(new ByteArrayInputStream(data));
            orientation = exif.getAttributeInt(ExifInterface.TAG_ORIENTATION, orientation);
        } catch (IOException ignored) { /* EXIF is optional. */ }
        int rotation = switch (orientation) {
            case ExifInterface.ORIENTATION_ROTATE_90 -> 90;
            case ExifInterface.ORIENTATION_ROTATE_180 -> 180;
            case ExifInterface.ORIENTATION_ROTATE_270 -> 270;
            case ExifInterface.ORIENTATION_UNDEFINED -> decoded.getWidth() > decoded.getHeight() ? angle : 0;
            default -> 0;
        };
        Matrix matrix = new Matrix();
        matrix.postRotate(rotation);
        Bitmap display = rotation == 0 ? decoded : Bitmap.createBitmap(decoded, 0, 0,
                decoded.getWidth(), decoded.getHeight(), matrix, true);
        return new JpegPhoto(data, display);
    }
}
