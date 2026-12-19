package org.guikits.telemoji;

import android.app.Activity;
import android.app.Instrumentation;
import android.content.Intent;
import android.graphics.Bitmap;
import android.net.Uri;
import android.os.Build;
import android.provider.MediaStore;

import androidx.core.content.FileProvider;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.Arrays;

// Intercept external activities only during the isolated test. Exercise the
// same content streams, URI grants, Activity results and JNI as normal taps.
final class AttachmentMonitor extends Instrumentation.ActivityMonitor {
    static final int COLOR = 0xffdc1779;
    private final Activity activity;
    private final byte[] photo, document = "Test document".getBytes(StandardCharsets.UTF_8);
    private final Uri library, file;
    private volatile int imports, shares;
    private volatile String failure;

    AttachmentMonitor(Activity activity) throws Exception {
        this.activity = activity;
        Bitmap sample = Bitmap.createBitmap(240, 180, Bitmap.Config.ARGB_8888);
        sample.eraseColor(COLOR);
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        sample.compress(Bitmap.CompressFormat.PNG, 100, data);
        sample.recycle();
        photo = data.toByteArray();
        library = fixture("Library.png", photo);
        file = fixture("Notes.txt", document);
    }

    private Uri fixture(String name, byte[] bytes) throws Exception {
        File dir = new File(activity.getCacheDir(), "guikits-attachments/test");
        dir.mkdirs();
        File target = new File(dir, name);
        Files.write(target.toPath(), bytes);
        return FileProvider.getUriForFile(activity, activity.getPackageName() + ".fixtures", target);
    }

    @Override public Instrumentation.ActivityResult onStartActivity(Intent intent) {
        try {
            if (Intent.ACTION_CHOOSER.equals(intent.getAction())) {
                Intent send = intent.getParcelableExtra(Intent.EXTRA_INTENT);
                Uri uri = send.getParcelableExtra(Intent.EXTRA_STREAM);
                if (!Intent.ACTION_SEND.equals(send.getAction()) ||
                        (send.getFlags() & Intent.FLAG_GRANT_READ_URI_PERMISSION) == 0 ||
                        (send.getFlags() & Intent.FLAG_GRANT_WRITE_URI_PERMISSION) != 0 ||
                        !uri.getAuthority().equals(activity.getPackageName() + ".guikits.attachments"))
                    throw new AssertionError("Missing read-only grant");
                byte[] expected = imports == 4 ? document : photo;
                try (InputStream in = activity.getContentResolver().openInputStream(uri)) {
                    ByteArrayOutputStream out = new ByteArrayOutputStream();
                    byte[] buffer = new byte[1024];
                    int count;
                    while ((count = in.read(buffer)) > 0) out.write(buffer, 0, count);
                    if (!Arrays.equals(expected, out.toByteArray())) throw new AssertionError("Wrong file");
                }
                ++shares;
            } else {
                ++imports;
                if (imports <= 2) {
                    String picker = Build.VERSION.SDK_INT >= 33
                            ? MediaStore.ACTION_PICK_IMAGES : Intent.ACTION_OPEN_DOCUMENT;
                    if (!picker.equals(intent.getAction()) || !"image/*".equals(intent.getType()))
                        throw new AssertionError("Wrong library intent");
                    if (imports == 2)
                        return new Instrumentation.ActivityResult(Activity.RESULT_OK, new Intent().setData(library));
                } else if (imports == 3 && MediaStore.ACTION_IMAGE_CAPTURE.equals(intent.getAction())) {
                    Uri target = intent.getParcelableExtra(MediaStore.EXTRA_OUTPUT);
                    if ((intent.getFlags() & Intent.FLAG_GRANT_WRITE_URI_PERMISSION) == 0)
                        throw new AssertionError("Camera cannot write");
                    try (OutputStream out = activity.getContentResolver().openOutputStream(target)) {
                        out.write(photo);
                    }
                    return new Instrumentation.ActivityResult(Activity.RESULT_OK, null);
                } else if (imports == 4 && Intent.ACTION_OPEN_DOCUMENT.equals(intent.getAction())) {
                    return new Instrumentation.ActivityResult(Activity.RESULT_OK, new Intent().setData(file));
                } else throw new AssertionError("Unexpected action " + intent.getAction());
            }
        } catch (Exception | AssertionError e) {
            failure = e.toString();
        }
        return new Instrumentation.ActivityResult(Activity.RESULT_CANCELED, null);
    }

    void check(int count) {
        if (failure != null) throw new AssertionError(failure);
        if (imports != count) throw new AssertionError("Expected picker " + count + ", saw " + imports);
    }

    void verifyShare(int count) {
        check(count + 1);
        if (shares != count) throw new AssertionError("Missing share " + count);
    }
}
