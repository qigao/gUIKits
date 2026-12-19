package org.guikits.pocketnotes;

import android.Manifest;
import android.app.Activity;
import android.content.SharedPreferences;
import android.content.res.AssetManager;
import org.guikits.mobile.DeviceServices;
import android.graphics.Insets;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import org.guikits.mobile.DisplayFrames;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.VelocityTracker;
import android.animation.ValueAnimator;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.ViewConfiguration;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.widget.EditText;
import android.widget.LinearLayout;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.lang.ref.WeakReference;
import android.os.Handler;
import android.os.Looper;

public final class NotesActivity extends Activity {
    static { System.loadLibrary("guikits_android_notes"); }

    private static native long nativeCreate(byte[] xml, byte[] styles, byte[] script, byte[] note, Runnable wake);
    private static native void nativeActive(long host, boolean active);
    private static native void nativeAttach(long host, Surface surface, float density, AssetManager assets, boolean profile);
    private static native void nativeDetach(long host);
    private static native void nativeResize(long host, Surface surface, float density, int width, int height);
    private static native int nativeDraw(long host, float hz, double elapsed, long timestamp, boolean reduced);
    private static native void nativeFling(long host, float velocity);
    private static native int nativeTap(long host, float x, float y);
    private static native void nativeScroll(long host, float distance);
    private static native void nativeEdit(long host, byte[] note);
    private static native void nativeStatus(long host, byte[] message);
    private static native void nativeDestroy(long host);

    private static final int SAVE = 1, REMIND = 2, THEME = 3;
    private static final Handler MAIN = new Handler(Looper.getMainLooper());
    private NotesView view;
    private EditText editor;
    private SharedPreferences storage;
    private long revision;
    private boolean active;
    private boolean dark;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        if (Build.VERSION.SDK_INT >= 33) setRecentsScreenshotEnabled(false);
        else getWindow().addFlags(WindowManager.LayoutParams.FLAG_SECURE);
        storage = getSharedPreferences("notes", MODE_PRIVATE);
        String note = storage.getString("saved", "");
        if (state != null) note = state.getString("draft", note);
        WeakReference<NotesActivity> owner = new WeakReference<>(this);
        Runnable wake = () -> MAIN.post(() -> {
            NotesActivity activity = owner.get();
            if (activity != null && activity.active && activity.view.host != 0) activity.view.requestFrame();
        });
        long host = nativeCreate(asset("notes.xml"), asset("notes.styles.json"), asset("notes.toad"),
                                 note.getBytes(StandardCharsets.UTF_8), wake);
        view = new NotesView(host);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setFocusableInTouchMode(true);
        root.requestFocus();
        getWindow().getDecorView().setSystemUiVisibility(
                android.view.View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR | android.view.View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR);
        root.addView(view, new LinearLayout.LayoutParams(-1, 0, 3));
        editor = new EditText(this);
        editor.setGravity(Gravity.TOP | Gravity.START);
        editor.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_MULTI_LINE);
        editor.setTextSize(16);
        editor.setHint("# Title\nWrite **Markdown** here");
        editor.setContentDescription("Markdown source");
        editor.setHorizontallyScrolling(false);
        int pad = Math.round(16 * getResources().getDisplayMetrics().density);
        editor.setPadding(pad, pad, pad, pad);
        editor.setSaveEnabled(false);
        editor.setText(note);
        editor.setSelection(note.length());
        styleEditor();
        editor.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence s, int start, int count, int after) {}
            @Override public void onTextChanged(CharSequence s, int start, int before, int count) {}
            @Override public void afterTextChanged(Editable text) {
                ++revision;
                view.sourceChanged = true;
                view.requestFrame();
            }
        });
        root.addView(editor, new LinearLayout.LayoutParams(-1, 0, 2));
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_RESIZE);
            root.setOnApplyWindowInsetsListener((v, insets) -> {
                Insets bounds = insets.getInsets(WindowInsets.Type.systemBars()
                        | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
                v.setPadding(bounds.left, bounds.top, bounds.right, bounds.bottom);
                return WindowInsets.CONSUMED;
            });
        }
        setContentView(root);
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        // Avoid overflowing the activity-state transaction for large documents.
        if (editor.length() <= 65536) state.putString("draft", editor.getText().toString());
    }

    private void styleEditor() {
        editor.setBackgroundColor(dark ? 0xff1d232a : 0xffffffff);
        editor.setTextColor(dark ? 0xffe2e8f0 : 0xff172033);
        editor.setHintTextColor(dark ? 0xffa1aec2 : 0xff627084);
    }

    @Override protected void onResume() {
        super.onResume();
        active = true;
        nativeActive(view.host, true);
        if (view.attached) view.frames.start();
        view.requestFrame();
    }

    @Override protected void onPause() {
        active = false;
        view.endGesture();
        view.frames.stop();
        nativeActive(view.host, false);
        super.onPause();
    }

    private void status(String message) {
        if (view.host == 0) return;
        nativeStatus(view.host, message.getBytes(StandardCharsets.UTF_8));
        view.requestFrame();
        if (active) view.announceForAccessibility(message);
    }

    private void save() {
        long savedRevision = revision;
        String source = editor.getText().toString();
        status("Saving…");
        SharedPreferences store = storage;
        WeakReference<NotesActivity> owner = new WeakReference<>(this);
        boolean accepted = NotesRuntime.nativeWrite(() -> {
            boolean success;
            try {
                success = store.edit().putString("saved", source).commit();
            } catch (RuntimeException failure) {
                success = false;
            }
            String result = success ? "Saved on device" : "Save failed";
            MAIN.post(() -> {
                NotesActivity activity = owner.get();
                if (activity != null && savedRevision == activity.revision) activity.status(result);
            });
        });
        if (!accepted) status("Save busy. Try again.");
    }

    private void remind() {
        if (Build.VERSION.SDK_INT < 33 ||
                DeviceServices.request(this, Manifest.permission.POST_NOTIFICATIONS, REMIND))
            status(ReminderService.schedule(this));
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(code, permissions, results);
        if (code == REMIND) {
            status(DeviceServices.granted(results)
                    ? ReminderService.schedule(this) : "Notifications off");
        }
    }

    @Override protected void onDestroy() {
        if (view != null) view.close();
        super.onDestroy();
    }

    private byte[] asset(String name) {
        try (InputStream input = getAssets().open(name);
             ByteArrayOutputStream output = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[4096];
            for (int size; (size = input.read(buffer)) != -1;) output.write(buffer, 0, size);
            return output.toByteArray();
        } catch (IOException e) {
            throw new IllegalStateException("Missing gUIkits asset " + name, e);
        }
    }

    private final class NotesView extends SurfaceView implements SurfaceHolder.Callback {
        private boolean sourceChanged;
        private long lastPreview;
        private final DisplayFrames frames = new DisplayFrames(this, this::drawFrame);
        private final float touchSlop;
        private long host;
        private boolean attached;
        private boolean dragging;
        private VelocityTracker velocity;

        private void endGesture() {
            if (velocity != null) velocity.recycle();
            velocity = null;
            dragging = false;
        }
        private float downX, downY, lastY;

        NotesView(long host) {
            super(NotesActivity.this);
            this.host = host;
            touchSlop = ViewConfiguration.get(getContext()).getScaledTouchSlop();
            getHolder().setFormat(PixelFormat.RGBA_8888);
            getHolder().addCallback(this);
        }

        @Override public void surfaceCreated(SurfaceHolder holder) {
            try {
                nativeAttach(host, holder.getSurface(), density(), getAssets(), DisplayFrames.profiling());
            } catch (IllegalStateException failure) {
                android.util.Log.e("PocketNotes", "Preview unavailable", failure);
                android.widget.Toast.makeText(NotesActivity.this, "Preview unavailable. Check GLES support.",
                        android.widget.Toast.LENGTH_LONG).show();
                return;
            }
            attached = true;
            if (active) frames.start();
        }

        @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            if (!attached) return;
            nativeResize(host, holder.getSurface(), density(), width, height);
            requestFrame();
        }

        @Override public void surfaceDestroyed(SurfaceHolder holder) {
            endGesture();
            frames.stop();
            if (attached) nativeDetach(host);
            attached = false;
        }

        private float density() { return getResources().getDisplayMetrics().density; }

        private void publishSource() {
            if (!sourceChanged) return;
            nativeEdit(host, editor.getText().toString().getBytes(StandardCharsets.UTF_8));
            sourceChanged = false;
        }

        private void requestFrame() { frames.request(); }

        private int drawFrame(long time, float hz, boolean limited, double elapsed) {
            if (!active || !attached) return -1;
            int previewDelay = -1;
            if (sourceChanged && limited && lastPreview != 0 && time - lastPreview < 100_000_000L) {
                previewDelay = Math.max(1, 100 - (int)((time - lastPreview) / 1_000_000L));
            } else if (sourceChanged) {
                lastPreview = time;
                publishSource();
            }
            int next = nativeDraw(host, hz, elapsed, time, !ValueAnimator.areAnimatorsEnabled());
            return next == 0 ? 0 : previewDelay;
        }

        @Override public boolean onTouchEvent(MotionEvent event) {
            if (!active || !attached) return false;
            if (event.getActionMasked() == MotionEvent.ACTION_DOWN) {
                endGesture();
                velocity = VelocityTracker.obtain();
                nativeFling(host, 0);
            }
            if (velocity == null) return false;
            velocity.addMovement(event);
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    downX = event.getX();
                    lastY = downY = event.getY();
                    dragging = false;
                    return true;
                case MotionEvent.ACTION_MOVE:
                    float y = event.getY();
                    if (dragging || Math.abs(y - downY) > touchSlop) {
                        dragging = true;
                        nativeScroll(host, (lastY - y) / density());
                        lastY = y;
                        requestFrame();
                    }
                    return true;
                case MotionEvent.ACTION_UP:
                    if (!dragging && Math.abs(event.getX() - downX) <= touchSlop) {
                        publishSource();
                        int action = nativeTap(host, event.getX() / density(), event.getY() / density());
                        if (action == SAVE) save();
                        if (action == REMIND) remind();
                        if (action == THEME) {
                            dark = !dark;
                            styleEditor();
                        }
                        requestFrame();
                        performClick();
                    } else if (dragging) {
                        velocity.computeCurrentVelocity(1000);
                        nativeFling(host, -velocity.getYVelocity() / density());
                        requestFrame();
                    }
                    endGesture();
                    return true;
                case MotionEvent.ACTION_CANCEL:
                    endGesture();
                    return true;
                default:
                    return true;
            }
        }

        @Override public boolean performClick() {
            super.performClick();
            return true;
        }

        void close() {
            frames.stop();
            getHolder().removeCallback(this);
            if (attached) surfaceDestroyed(getHolder());
            nativeDestroy(host);
            host = 0;
        }
    }
}
