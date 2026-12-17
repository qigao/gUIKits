package org.guikits.pocketnotes;

import android.app.Activity;
import android.content.SharedPreferences;
import android.graphics.Insets;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.Selection;
import android.text.SpannableStringBuilder;
import android.view.Choreographer;
import android.view.KeyCharacterMap;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.ViewConfiguration;
import android.view.WindowInsets;
import android.view.WindowManager;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import android.widget.FrameLayout;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;

public final class NotesActivity extends Activity {
    static { System.loadLibrary("guikits_android_notes"); }

    private static native long nativeCreate(byte[] xml, byte[] styles, byte[] script, byte[] note);
    private static native void nativeAttach(long host, Surface surface, float density);
    private static native void nativeDetach(long host);
    private static native void nativeResize(long host, Surface surface, float density, int width, int height);
    private static native void nativeDraw(long host);
    private static native int nativeTap(long host, float x, float y);
    private static native void nativeScroll(long host, float distance);
    private static native void nativeEdit(long host, byte[] note);
    private static native void nativeDestroy(long host);

    private NotesView view;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        SharedPreferences storage = getSharedPreferences("notes", MODE_PRIVATE);
        String note = state != null ? state.getString("draft", "") : storage.getString("saved", "");
        byte[] text = note.getBytes(StandardCharsets.UTF_8);
        long host = nativeCreate(asset("notes.xml"), asset("notes.styles.json"), asset("notes.toad"), text);
        view = new NotesView(host, note, storage);

        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xff171f32);
        root.addView(view, new FrameLayout.LayoutParams(-1, -1));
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
        state.putString("draft", view.text.toString());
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
        private final SharedPreferences storage;
        private final Editable text;
        private final float touchSlop;
        private long host;
        private boolean attached;
        private boolean framePosted;
        private boolean isEditing;
        private boolean dragging;
        private float downX, downY, lastY;

        NotesView(long host, String note, SharedPreferences storage) {
            super(NotesActivity.this);
            this.host = host;
            this.storage = storage;
            text = new SpannableStringBuilder(note);
            Selection.setSelection(text, text.length());
            touchSlop = ViewConfiguration.get(getContext()).getScaledTouchSlop();
            setFocusableInTouchMode(true);
            getHolder().setFormat(PixelFormat.RGBA_8888);
            getHolder().addCallback(this);
        }

        @Override public void surfaceCreated(SurfaceHolder holder) {
            nativeAttach(host, holder.getSurface(), density());
            attached = true;
            requestFrame();
        }

        @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            nativeResize(host, holder.getSurface(), density(), width, height);
            if (attached) nativeDraw(host);
        }

        @Override public void surfaceDestroyed(SurfaceHolder holder) {
            if (attached) nativeDetach(host);
            attached = false;
        }

        private float density() { return getResources().getDisplayMetrics().density; }

        private void requestFrame() {
            if (framePosted || !attached) return;
            framePosted = true;
            Choreographer.getInstance().postFrameCallback(time -> {
                framePosted = false;
                if (attached) nativeDraw(host);
            });
        }

        @Override public boolean onTouchEvent(MotionEvent event) {
            if (!attached) return false;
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
                        int action = nativeTap(host, event.getX() / density(), event.getY() / density());
                        if ((action & 2) != 0) {
                            storage.edit().putString("saved", text.toString()).apply();
                            announceForAccessibility("Note saved on this device.");
                        }
                        setEditing((action & 1) != 0);
                        requestFrame();
                        performClick();
                    }
                    return true;
                case MotionEvent.ACTION_CANCEL:
                    dragging = false;
                    return true;
                default:
                    return true;
            }
        }

        @Override public boolean performClick() {
            super.performClick();
            return true;
        }

        private void setEditing(boolean editing) {
            InputMethodManager keyboard = getSystemService(InputMethodManager.class);
            boolean changed = isEditing != editing;
            isEditing = editing;
            if (editing) {
                requestFocus();
                if (changed) keyboard.restartInput(this);
                keyboard.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT);
            } else if (changed) {
                keyboard.hideSoftInputFromWindow(getWindowToken(), 0);
            }
        }

        @Override public boolean onCheckIsTextEditor() { return isEditing; }

        @Override public boolean onKeyDown(int code, KeyEvent event) {
            if (!isEditing) return super.onKeyDown(code, event);
            if (code == KeyEvent.KEYCODE_ENTER) {
                setEditing(false);
                return true;
            }
            int anchor = Math.max(0, Selection.getSelectionStart(text));
            int caret = Math.max(0, Selection.getSelectionEnd(text));
            int start = Math.min(anchor, caret);
            int end = Math.max(anchor, caret);
            if (code == KeyEvent.KEYCODE_DEL) {
                if (start == end && start > 0) start = Character.offsetByCodePoints(text, start, -1);
                text.delete(start, end);
                Selection.setSelection(text, start);
                return publish(true);
            }
            int character = event.getUnicodeChar();
            if (character == 0 || Character.isISOControl(character)
                    || (character & KeyCharacterMap.COMBINING_ACCENT) != 0) {
                return super.onKeyDown(code, event);
            }
            String input = new String(Character.toChars(character));
            text.replace(start, end, input);
            Selection.setSelection(text, start + input.length());
            return publish(true);
        }

        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            if (!isEditing) return null;
            info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES;
            info.imeOptions = EditorInfo.IME_ACTION_DONE;
            info.initialSelStart = Selection.getSelectionStart(text);
            info.initialSelEnd = Selection.getSelectionEnd(text);
            return new BaseInputConnection(this, true) {
                @Override public Editable getEditable() { return text; }
                @Override public boolean commitText(CharSequence value, int cursor) {
                    return publish(super.commitText(value, cursor));
                }
                @Override public boolean setComposingText(CharSequence value, int cursor) {
                    return publish(super.setComposingText(value, cursor));
                }
                @Override public boolean deleteSurroundingText(int before, int after) {
                    return publish(super.deleteSurroundingText(before, after));
                }
                @Override public boolean deleteSurroundingTextInCodePoints(int before, int after) {
                    return publish(super.deleteSurroundingTextInCodePoints(before, after));
                }
                @Override public boolean performEditorAction(int action) {
                    if (action != EditorInfo.IME_ACTION_DONE) return false;
                    finishComposingText();
                    setEditing(false);
                    return true;
                }
            };
        }

        private boolean publish(boolean changed) {
            if (changed && host != 0) {
                nativeEdit(host, text.toString().getBytes(StandardCharsets.UTF_8));
                requestFrame();
            }
            return changed;
        }

        void close() {
            getHolder().removeCallback(this);
            if (attached) surfaceDestroyed(getHolder());
            nativeDestroy(host);
            host = 0;
        }
    }
}
