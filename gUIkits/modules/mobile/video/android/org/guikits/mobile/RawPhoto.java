package org.guikits.mobile;

import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.DngCreator;
import android.hardware.camera2.TotalCaptureResult;
import android.media.ExifInterface;
import android.media.Image;
import java.io.IOException;
import java.io.OutputStream;

// Callback-scoped sensor data. The caller chooses the DNG destination.
public final class RawPhoto {
    public final Image image;
    public final CameraCharacteristics camera;
    public final TotalCaptureResult result;
    public final int rotation;

    RawPhoto(Image image, CameraCharacteristics camera, TotalCaptureResult result, int rotation) {
        this.image = image;
        this.camera = camera;
        this.result = result;
        this.rotation = rotation;
    }

    // Encode while the borrowed image is live. The returned bytes can
    // outlive both the callback and the camera, within the caller's budget.
    public DngPhoto retainDng(int maxBytes) throws IOException {
        DngPhoto.Encoder buffer = new DngPhoto.Encoder(maxBytes);
        writeDng(buffer);
        return buffer.finish(image.getWidth(), image.getHeight(), rotation, image.getTimestamp() / 1000);
    }

    public void writeDng(OutputStream output) throws IOException {
        int orientation = switch (rotation) {
            case 0 -> ExifInterface.ORIENTATION_NORMAL;
            case 90 -> ExifInterface.ORIENTATION_ROTATE_90;
            case 180 -> ExifInterface.ORIENTATION_ROTATE_180;
            case 270 -> ExifInterface.ORIENTATION_ROTATE_270;
            default -> throw new IllegalArgumentException("Invalid RAW rotation");
        };
        try (DngCreator creator = new DngCreator(camera, result)) {
            creator.setOrientation(orientation);
            creator.writeImage(output, image);
        }
    }
}
