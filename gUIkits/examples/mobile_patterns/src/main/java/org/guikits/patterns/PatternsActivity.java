package org.guikits.patterns;

import android.animation.ValueAnimator;
import android.app.Activity;
import android.content.Intent;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.Insets;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.SystemClock;
import android.provider.OpenableColumns;
import android.view.DragAndDropPermissions;
import android.view.DragEvent;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.MotionEvent;
import android.view.HapticFeedbackConstants;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.FrameLayout;
import java.io.InputStream;
import java.io.IOException;
import java.io.File;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import org.guikits.mobile.BackGesture;
import org.guikits.mobile.DisplayFrames;
import static java.nio.charset.StandardCharsets.UTF_8;

public final class PatternsActivity extends Activity implements SurfaceHolder.Callback, BackGesture.Handler {
    static { System.loadLibrary("guikits_android_patterns"); }

    private static native long create(byte[] path, boolean launch);
    private static native void destroy(long host);
    private static native void surface(long host, Surface surface, float density, int width, int height);
    private static native int draw(long host, long time, long elapsedNanos, float hz,
                                   double elapsed, boolean reduced);
    private static native void visibility(long host, boolean active, boolean background);
    private static native void trim(long host);
    private static native float[] saveView(long host);
    private static native void restoreView(long host, float[] view, long awayMs);
    private static final String SAVED_VIEW = "pocket.view.v2";
    private static final String SAVED_TIME = "pocket.elapsed";
    private long lastTimerTick;
    private static native int pointer(long host, int action, float x, float y, long time);
    private static native void pinch(long host, float x, float y, float factor, float dx, float dy);
    private static native int feedback(long host);
    private static native void appearance(long host, boolean dark);
    private static native void edit(long host, byte[] text);
    private static native void input(long host, byte[] text, long size);
    private static native byte[] value(long host);

    private long host;
    private boolean presented;
    private Runnable removeLaunchScreen;
    private final BackGesture back = new BackGesture(this, this);
    private boolean backGesture, previewing;
    private SurfaceView view;
    private DisplayFrames frames;
    private EditText editor;
    private int field;
    private boolean active, attached, syncing, trackingTouch, dragging, scrolling;
    private float lastY, startY, startX;
    private boolean decidingAxis, darkBars;
    private boolean multi;
    private int firstId, secondId;
    private float centerX, centerY, span;
    private static final int CHOOSE = 1;
    private static final int PRESS = 0, MOVE = 1, RELEASE = 2, CANCEL = 3, TAP = 4,
            SCROLL = 5, BACK = 6, SUBMIT = 7, DROP_ZONE = 8, END_SCROLL = 9,
            BACK_START = 10, BACK_PROGRESS = 11, BACK_CANCEL = 12, BACK_COMMIT = 13;
    private int dispatch(int action, float x, float y) {
        return pointer(host, action, x, y, System.nanoTime());
    }
    private float density() { return getResources().getDisplayMetrics().density; }

    @Override protected void onCreate(Bundle state) {
        super.onCreate(state);
        if (Build.VERSION.SDK_INT >= 31) {
            // Hand off the system icon directly to the matching gUIkits frame.
            getSplashScreen().setOnExitAnimationListener(screen -> {
                if (presented) screen.remove();
                else removeLaunchScreen = screen::remove;
            });
        }
        // gCanvas opens these assets by filename.
        for (String name : new String[]{"peaks.jpg", "island.jpg", "dunes.jpg", "clouds.jpg",
                                       "stay0.jpg", "stay1.jpg", "stay2.jpg",
                                       "tokyo.png", "studio-ui-sc.otf"}) {
            try (InputStream asset = getAssets().open(name)) {
                Files.copy(asset, new File(getFilesDir(), name).toPath(), StandardCopyOption.REPLACE_EXISTING);
            } catch (IOException error) {
                throw new IllegalStateException("Missing asset " + name, error);
            }
        }
        host = create((getFilesDir().getAbsolutePath() + "/").getBytes(UTF_8), state == null);
        if (state != null && state.containsKey(SAVED_VIEW)) {
            long now = SystemClock.elapsedRealtime();
            lastTimerTick = state.getLong(SAVED_TIME, now);
            restoreView(host, state.getFloatArray(SAVED_VIEW), Math.max(0, now - lastTimerTick));
            lastTimerTick = now;
        }
        boolean night = updateAppearance(getResources().getConfiguration());
        FrameLayout root = new FrameLayout(this);
        view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        frames = new DisplayFrames(view, (time, hz, limited, elapsed) -> {
            long now = SystemClock.elapsedRealtimeNanos();
            lastTimerTick = now / 1_000_000L;
            int delay = draw(host, time, now, hz, elapsed, !ValueAnimator.areAnimatorsEnabled());
            presented = true;
            if (removeLaunchScreen != null) {
                removeLaunchScreen.run();
                removeLaunchScreen = null;
            }
            int stateFlags = feedback(host);
            if ((stateFlags & 1) != 0) view.performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
            if (((stateFlags & 2) != 0) != darkBars) setBars(root, !darkBars);
            enableBack((stateFlags & 4) != 0);
            return delay;
        });
        view.setOnTouchListener(this::touch);
        view.setOnDragListener(this::drag);
        root.addView(view);
        // The native input and slots paint the text. This editor owns the IME connection.
        editor = new EditText(this);
        editor.setSingleLine();
        editor.setSaveEnabled(false);
        editor.setAlpha(0);
        root.addView(editor, 1, 1);
        editor.addTextChangedListener(new TextWatcher() {
            public void beforeTextChanged(CharSequence text, int start, int count, int after) {}
            public void onTextChanged(CharSequence text, int start, int before, int count) {}
            public void afterTextChanged(Editable text) {
                if (syncing || field == 0 || !attached) return;
                edit(host, text.toString().getBytes(UTF_8));
                if (field == 2) syncText();
                frames.request();
            }
        });
        editor.setOnEditorActionListener((v, action, event) -> {
            int next = dispatch(SUBMIT, 0, 0);
            if (field == 2) next = 0;
            focus(next);
            frames.request();
            return true;
        });
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            // The inset area follows the root when the user overrides system night mode.
            getWindow().setStatusBarColor(android.graphics.Color.TRANSPARENT);
            getWindow().setNavigationBarColor(android.graphics.Color.TRANSPARENT);
            root.setOnApplyWindowInsetsListener((v, insets) -> {
                Insets b = insets.getInsets(WindowInsets.Type.systemBars()
                        | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
                v.setPadding(b.left, b.top, b.right, b.bottom);
                return WindowInsets.CONSUMED;
            });
        }
        setContentView(root);
        setBars(root, night);
    }

    private boolean updateAppearance(Configuration config) {
        boolean night = (config.uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
        appearance(host, night);
        return night;
    }

    @Override public void onConfigurationChanged(Configuration config) {
        super.onConfigurationChanged(config);
        updateAppearance(config);
        frames.request();
    }

    private void setBars(View root, boolean dark) {
        darkBars = dark;
        int color = getColor(dark ? R.color.board_dark : R.color.board_light);
        root.setBackgroundColor(color);
        if (Build.VERSION.SDK_INT >= 30) {
            int light = WindowInsetsController.APPEARANCE_LIGHT_STATUS_BARS
                    | WindowInsetsController.APPEARANCE_LIGHT_NAVIGATION_BARS;
            getWindow().getInsetsController().setSystemBarsAppearance(dark ? 0 : light, light);
        } else {
            getWindow().setStatusBarColor(color);
            getWindow().setNavigationBarColor(color);
            root.setSystemUiVisibility(dark ? 0 : View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR
                    | View.SYSTEM_UI_FLAG_LIGHT_NAVIGATION_BAR);
        }
    }

    private void syncText() {
        String next = new String(value(host), UTF_8);
        if (next.contentEquals(editor.getText())) return;
        syncing = true;
        editor.setText(next);
        editor.setSelection(next.length());
        syncing = false;
    }

    private void focus(int next) {
        InputMethodManager ime = getSystemService(InputMethodManager.class);
        if (next == 0 || next == 3) {
            field = 0;
            ime.hideSoftInputFromWindow(editor.getWindowToken(), 0);
            editor.clearFocus();
            if (next == 3) {
                Intent choose = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE);
                choose.setType("*/*").putExtra(Intent.EXTRA_MIME_TYPES,
                        new String[]{"image/jpeg", "image/png"});
                startActivityForResult(choose, CHOOSE);
            }
            return;
        }
        if (next != field) {
            syncing = true;
            editor.setInputType(next == 2 ? InputType.TYPE_CLASS_NUMBER : InputType.TYPE_CLASS_TEXT);
            editor.setImeOptions(next == 2 ? EditorInfo.IME_ACTION_DONE : EditorInfo.IME_ACTION_SEARCH);
            field = next;
            syncing = false;
            ime.restartInput(editor);
        }
        syncText();
        editor.requestFocus();
        if (field == 2 && editor.length() == 6) editor.selectAll();
        ime.showSoftInput(editor, InputMethodManager.SHOW_IMPLICIT);
    }

    @Override protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != CHOOSE || result != RESULT_OK || data == null || data.getData() == null) return;
        inspect(data.getData());
    }

    private boolean drag(View v, DragEvent event) {
        if (!attached) return false;
        int action = event.getAction();
        boolean inside = action == DragEvent.ACTION_DRAG_LOCATION || action == DragEvent.ACTION_DROP;
        int zone = dispatch(DROP_ZONE, inside ? event.getX()/density() : -1,
                                   inside ? event.getY()/density() : -1);
        frames.request();
        if (action != DragEvent.ACTION_DROP) return zone != 0;
        if (zone != 2 || event.getClipData() == null || event.getClipData().getItemCount() != 1) return false;
        Uri uri = event.getClipData().getItemAt(0).getUri();
        if (uri == null || !"content".equals(uri.getScheme())) return false;
        DragAndDropPermissions permission = requestDragAndDropPermissions(event);
        try {
            inspect(uri);
            return true;
        } finally {
            if (permission != null) permission.release();
        }
    }

    private void inspect(Uri uri) {
        String name = "unknown.jpg";
        long bytes = -1;
        try (Cursor c = getContentResolver().query(uri,
                new String[]{OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) {
                name = c.getString(0);
                if (!c.isNull(1)) bytes = Math.max(-1, c.getLong(1));
            }
        } catch (RuntimeException unavailable) {
            bytes = -1;
        }
        input(host, name.getBytes(UTF_8), bytes);
        frames.request();
    }

    private void updatePinch(MotionEvent event) {
        int first = event.findPointerIndex(firstId), second = event.findPointerIndex(secondId);
        if (first < 0 || second < 0) return;
        float ax = event.getX(first), ay = event.getY(first);
        float bx = event.getX(second), by = event.getY(second);
        float x = (ax + bx) / (2 * density()), y = (ay + by) / (2 * density());
        float next = (float) Math.hypot(ax - bx, ay - by);
        if (span > 1 && next > 1)
            pinch(host, centerX, centerY, next / span, x - centerX, y - centerY);
        span = next;
        centerX = x;
        centerY = y;
    }

    private void cancelTouch() {
        if (attached && dragging) dispatch(CANCEL, 0, 0);
        trackingTouch = dragging = scrolling = decidingAxis = multi = false;
    }

    private boolean touch(View v, MotionEvent event) {
        if (!attached || !active || backGesture) return false;
        // Ignore the tail of an interrupted gesture after Back, resume or a new surface.
        if (!trackingTouch && event.getActionMasked() != MotionEvent.ACTION_DOWN) return false;
        float x = event.getX()/density(), y = event.getY()/density();
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (trackingTouch) cancelTouch();
                trackingTouch = true;
                multi = false;
                firstId = event.getPointerId(0);
                lastY = startY = y;
                startX = x;
                int mode = dispatch(PRESS, x, y);
                if (mode == 3) { // Dismissed the splash. Ignore the rest of this gesture.
                    trackingTouch = false;
                    break;
                }
                dragging = mode != 0;
                decidingAxis = mode == 2;
                scrolling = false;
                break;
            case MotionEvent.ACTION_POINTER_DOWN:
                if (!multi) {
                    if (dragging) dispatch(CANCEL, x, y);
                    dragging = false;
                    multi = true;
                    secondId = event.getPointerId(event.getActionIndex());
                    span = 0;
                    updatePinch(event);
                }
                break;
            case MotionEvent.ACTION_MOVE:
                if (decidingAxis && !multi) {
                    if (Math.hypot(x - startX, y - startY) < 6) break;
                    decidingAxis = false;
                    if (Math.abs(y - startY) > Math.abs(x - startX)) {
                        dispatch(CANCEL, x, y);
                        dragging = false;
                        scrolling = true;
                    }
                }
                if (multi) updatePinch(event);
                else if (dragging) dispatch(MOVE, x, y);
                else if (scrolling || Math.abs(y-startY) > 6) {
                    scrolling = true;
                    dispatch(SCROLL, 0, lastY-y);
                    lastY = y;
                }
                break;
            case MotionEvent.ACTION_UP:
                trackingTouch = false;
                if (multi) break;
                if (dragging) {
                    int next = dispatch(RELEASE, x, y);
                    if (next != 0 || field != 0) focus(next);
                } else if (scrolling) {
                    dispatch(END_SCROLL, x, y);
                } else focus(dispatch(TAP, x, y));
                dragging = false;
                break;
            case MotionEvent.ACTION_CANCEL:
                cancelTouch();
                break;
        }
        frames.requestInteraction();
        return true;
    }

    @Override public void onBackStarted(float progress, boolean fromRight) {
        if (backGesture) onBackCancelled();
        cancelTouch();
        backGesture = true;
        previewing = dispatch(BACK_START, progress, fromRight ? 1 : 0) != 0;
        frames.requestInteraction();
    }

    @Override public void onBackProgressed(float progress) {
        if (previewing) {
            dispatch(BACK_PROGRESS, progress, 0);
            frames.requestInteraction();
        }
    }

    @Override public void onBackCancelled() { finishBack(false); }

    @Override public void onBackInvoked() { finishBack(true); }

    private void finishBack(boolean commit) {
        backGesture = false;
        if (previewing) {
            previewing = false;
            dispatch(commit ? BACK_COMMIT : BACK_CANCEL, 0, 0);
            frames.request();
        } else if (commit) {
            handleBack();
        }
    }

    private void enableBack(boolean enabled) {
        back.setEnabled(enabled);
        if (!enabled && backGesture) onBackCancelled();
    }

    private boolean handleBack() {
        cancelTouch();
        if (!attached || dispatch(BACK, 0, 0) == 0) return false;
        focus(0);
        frames.request();
        return true;
    }

    @Override public void onBackPressed() {
        if (!handleBack()) super.onBackPressed();
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        surface(host, holder.getSurface(), density(), 0, 0);
        attached = true;
        if (active) frames.start();
    }
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (backGesture) enableBack(false);
        surface(host, holder.getSurface(), density(), width, height);
        frames.request();
    }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        enableBack(false);
        cancelTouch();
        frames.stop();
        attached = false;
        surface(host, null, density(), 0, 0);
    }
    @Override protected void onResume() {
        super.onResume();
        active = true;
        visibility(host, true, false);
        if (attached) frames.start();
    }
    @Override protected void onPause() {
        enableBack(false);
        cancelTouch();
        frames.stop();
        active = false;
        visibility(host, false, false);
        super.onPause();
    }
    @Override protected void onStop() {
        visibility(host, false, true);
        super.onStop();
    }

    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        // UI_HIDDEN alone is a normal switch away. Keep the context warm.
        if (host != 0 && (level >= TRIM_MEMORY_BACKGROUND || level == TRIM_MEMORY_RUNNING_CRITICAL))
            trim(host);
    }

    @Override protected void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        float[] viewState = saveView(host);
        if (viewState != null) {
            state.putFloatArray(SAVED_VIEW, viewState);
            state.putLong(SAVED_TIME, lastTimerTick);
        }
    }

    @Override protected void onDestroy() {
        frames.stop();
        enableBack(false);
        view.getHolder().removeCallback(this);
        destroy(host);
        host = 0;
        super.onDestroy();
    }
}
