package org.guikits.mobile;

import android.app.Activity;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Intent;
import android.database.Cursor;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.ImageDecoder;
import android.media.ThumbnailUtils;
import android.net.Uri;
import android.os.Build;
import android.provider.MediaStore;
import android.provider.OpenableColumns;

import androidx.core.content.FileProvider;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.UUID;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class Attachments implements AutoCloseable {
    // Matches AttachmentRequest::Kind. Only IDs and display metadata cross JNI.
    private static final int PHOTO = 1, CAMERA = 2, DOCUMENT = 3, SHARE = 4;
    private static final int LIMIT = 32 * 1024 * 1024;
    private static final String TOO_LARGE = "Choose a file up to 32 MB";

    private static native int[] nativeTake(long session);
    private static native boolean nativeFinish(long session, int id, byte[] name, byte[] preview,
                                                byte[] error, int bytes, byte[] path);

    private boolean complete(int id, File file, String preview, String error, int bytes) {
        if (closed) return false;
        String name = file == null ? "" : file.getName();
        String path = file == null ? "" : file.getAbsolutePath();
        boolean accepted = nativeFinish(session, id, name.getBytes(StandardCharsets.UTF_8),
                preview.getBytes(StandardCharsets.UTF_8), error.getBytes(StandardCharsets.UTF_8),
                bytes, path.getBytes(StandardCharsets.UTF_8));
        if (!closed) redraw.run();
        return accepted;
    }

    private final Activity activity;
    private final int requestCode;
    private final long session;
    private final Runnable redraw;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final HashMap<Integer, File> files = new HashMap<>();
    private final File root;
    private int pending, kind;
    private File capture;
    private String cameraActivity;

    // Optional, same-application capture activity. The default remains
    // the system camera. Both write the same private EXTRA_OUTPUT URI.
    public void setCameraActivity(String className) {
        if (closed || pending != 0) throw new IllegalStateException("Picker unavailable");
        cameraActivity = className;
    }
    private boolean closed;

    // The C++ session must outlive this adapter. Use a distinct request
    // code for each adapter that forwards results through this Activity.
    public Attachments(Activity activity, long session, int requestCode, Runnable redraw) {
        if (session == 0 || requestCode < 0 || requestCode > 0xffff)
            throw new IllegalArgumentException("Invalid attachment session or request code");
        this.activity = activity;
        this.session = session;
        this.requestCode = requestCode;
        this.redraw = redraw;
        root = new File(activity.getCacheDir(), "guikits-attachments");
        worker.execute(() -> {
            File[] folders = root.listFiles();
            if (folders == null) return;
            long cutoff = System.currentTimeMillis() - 86400000L;
            for (File folder : folders)
                if (folder.lastModified() < cutoff) discard(folder);
        });
    }

    private static void discard(File folder) {
        File[] files = folder.listFiles();
        if (files != null) for (File file : files) file.delete();
        folder.delete();
    }

    private File directory() throws IOException {
        File folder = new File(root, UUID.randomUUID().toString());
        if (!folder.mkdirs()) throw new IOException();
        return folder;
    }

    private Uri uri(File file) {
        return FileProvider.getUriForFile(activity, activity.getPackageName() + ".guikits.attachments", file);
    }

    static Intent cameraIntent(Activity activity, File target, String cameraActivity) {
        Uri output = FileProvider.getUriForFile(activity,
                activity.getPackageName() + ".guikits.attachments", target);
        // An in-process review screen requests CAMERA only on a user
        // gesture. ACTION_IMAGE_CAPTURE belongs to the system route.
        Intent intent = new Intent(cameraActivity == null ? MediaStore.ACTION_IMAGE_CAPTURE :
                "org.guikits.mobile.CAPTURE_ATTACHMENT")
                .putExtra(MediaStore.EXTRA_OUTPUT, output);
        if (cameraActivity == null) {
            intent.addFlags(Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_READ_URI_PERMISSION);
            intent.setClipData(ClipData.newRawUri("Camera", output));
        } else {
            intent.setClassName(activity, cameraActivity);
        }
        return intent;
    }

    public void dispatch() {
        if (closed) return;
        int[] request = nativeTake(session);
        if (request == null) return;
        int action = request[0], id = request[1], fileId = request[2];
        if (pending != 0) {
            complete(id, null, "", "Picker already open", 0);
            return;
        }
        kind = action;
        pending = id;
        capture = null;
        try {
            if (action == SHARE) {
                File file = files.get(fileId);
                if (file == null || !file.isFile()) throw new IOException();
                Uri content = uri(file);
                Intent send = new Intent(Intent.ACTION_SEND)
                        .setType(activity.getContentResolver().getType(content))
                        .putExtra(Intent.EXTRA_STREAM, content)
                        .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                send.setClipData(ClipData.newRawUri(file.getName(), content));
                activity.startActivity(Intent.createChooser(send, "Share file"));
                finish("");
                return;
            }
            Intent intent;
            if (action == CAMERA) {
                capture = new File(directory(), "Camera.jpg");
                intent = cameraIntent(activity, capture, cameraActivity);
            } else if (action == PHOTO && Build.VERSION.SDK_INT >= 33) {
                intent = new Intent(MediaStore.ACTION_PICK_IMAGES).setType("image/*");
            } else {
                intent = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE)
                        .setType(action == PHOTO ? "image/*" : "*/*");
            }
            activity.startActivityForResult(intent, requestCode);
        } catch (IOException | RuntimeException unavailable) {
            finish(action == SHARE ? "Unable to share this file" : "Picker unavailable");
        }
    }

    private void finish(String error) {
        if (capture != null) discard(capture.getParentFile());
        capture = null;
        int id = pending;
        pending = 0;
        complete(id, null, "", error, 0);
    }

    public boolean onActivityResult(int code, int status, Intent data) {
        if (code != requestCode) return false;
        if (pending == 0 || closed) return true;
        if (status != Activity.RESULT_OK) {
            finish("");
            return true;
        }
        Uri source = data == null ? null : data.getData();
        if (kind != CAMERA && (source == null || !"content".equals(source.getScheme())
                || (activity.getPackageName() + ".guikits.attachments").equals(source.getAuthority()))) {
            finish("Unable to open this file");
            return true;
        }
        int id = pending;
        boolean photo = kind != DOCUMENT;
        File camera = capture;
        capture = null;
        pending = 0;
        worker.execute(() -> importFile(id, source, camera, photo));
        return true;
    }

    private String name(Uri source, boolean photo) {
        String column = OpenableColumns.DISPLAY_NAME;
        try (Cursor cursor = activity.getContentResolver().query(source, new String[]{column}, null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                String label = cursor.getString(cursor.getColumnIndexOrThrow(column));
                if (label != null && label.length() <= 60 && !label.startsWith(".") &&
                        !label.trim().isEmpty() && !label.matches("(?s).*[\\\\/\\p{Cntrl}].*")) return label;
            }
        } catch (RuntimeException ignored) {
            // A stream provider can omit its display name.
        }
        return photo ? "Photo.jpg" : "Document";
    }

    private void importFile(int id, Uri source, File camera, boolean photo) {
        File dir = camera == null ? null : camera.getParentFile();
        try {
            if (dir == null) dir = directory();
            File file = camera != null ? camera : new File(dir, name(source, photo));
            if (camera == null) {
                ContentResolver resolver = activity.getContentResolver();
                try (InputStream in = resolver.openInputStream(source);
                     FileOutputStream out = new FileOutputStream(file)) {
                    if (in == null) throw new IOException();
                    byte[] buffer = new byte[65536];
                    int total = 0, n;
                    while ((n = in.read(buffer)) != -1) {
                        if (Thread.currentThread().isInterrupted()) throw new IOException();
                        if ((total += n) > LIMIT) throw new IOException(TOO_LARGE);
                        out.write(buffer, 0, n);
                    }
                }
            }
            if (file.length() > LIMIT) throw new IOException(TOO_LARGE);
            String preview = photo ? thumbnail(file) : "";
            int bytes = (int) file.length();
            activity.runOnUiThread(() -> {
                if (complete(id, file, preview, "", bytes))
                    files.put(id, file);
                else discard(file.getParentFile());
            });
        } catch (IOException | RuntimeException error) {
            if (dir != null) discard(dir);
            String message = TOO_LARGE.equals(error.getMessage()) ? TOO_LARGE : "Unable to import file";
            activity.runOnUiThread(() -> {
                complete(id, null, "", message, 0);
            });
        }
    }

    static String thumbnail(File file) throws IOException {
        Bitmap bitmap;
        if (Build.VERSION.SDK_INT >= 28) {
            bitmap = ImageDecoder.decodeBitmap(ImageDecoder.createSource(file), (decoder, info, src) -> {
                int edge = Math.max(info.getSize().getWidth(), info.getSize().getHeight());
                decoder.setAllocator(ImageDecoder.ALLOCATOR_SOFTWARE);
                decoder.setTargetSampleSize(Math.max(1, edge / 384));
            });
        } else {
            BitmapFactory.Options opts = new BitmapFactory.Options();
            opts.inJustDecodeBounds = true;
            BitmapFactory.decodeFile(file.getPath(), opts);
            opts.inSampleSize = 1;
            while (Math.max(opts.outWidth, opts.outHeight) / opts.inSampleSize > 768)
                opts.inSampleSize *= 2;
            opts.inJustDecodeBounds = false;
            bitmap = BitmapFactory.decodeFile(file.getPath(), opts);
        }
        if (bitmap == null) throw new IOException();
        Bitmap thumb = ThumbnailUtils.extractThumbnail(bitmap, 160, 160, ThumbnailUtils.OPTIONS_RECYCLE_INPUT);
        File preview = new File(file.getParentFile(), ".thumb.png");
        try (FileOutputStream out = new FileOutputStream(preview)) {
            if (!thumb.compress(Bitmap.CompressFormat.PNG, 100, out)) throw new IOException();
        } finally {
            thumb.recycle();
        }
        return preview.getPath();
    }

    @Override public void close() {
        if (closed) return;
        closed = true;
        File abandoned = capture;
        capture = null;
        if (abandoned != null) worker.execute(() -> discard(abandoned.getParentFile()));
        // Drain queued imports. Their completions see closed and discard the files.
        worker.shutdown();
    }
}
