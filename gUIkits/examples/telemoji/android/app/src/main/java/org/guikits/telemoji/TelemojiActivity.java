package org.guikits.telemoji;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Insets;
import android.graphics.PixelFormat;
import android.os.Build;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.Selection;
import android.text.SpannableStringBuilder;
import org.guikits.mobile.Attachments;
import org.guikits.mobile.BackGesture;
import org.guikits.mobile.DisplayFrames;
import org.guikits.mobile.DeviceServices;
import org.guikits.mobile.VoiceAccess;
import android.view.KeyEvent;
import android.view.ViewConfiguration;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.WindowInsets;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import android.widget.FrameLayout;

import java.io.File;
import java.nio.charset.StandardCharsets;

public final class TelemojiActivity extends Activity implements BackGesture.Handler {
    static { System.loadLibrary("guikits_android_telemoji"); }

    private static native long nativeCreate(byte[] data, byte[] emojiFontPath, byte[] preferencesPath);
    private static native void nativeSurface(long host, Surface surface, float density,
                                             int width, int height, boolean profile);
    private static native int nativeDraw(long host, float hz, double elapsed, long time,
                                         boolean resumed, boolean reduced);
    private static native boolean nativeLongPress(long host);
    private static native boolean nativePointer(long host, int phase, float x, float y, float elapsedMs);
    private static native boolean nativePollHasNext(long host);
    private Attachments attachments;
    private VoiceAccess audio;
    private static native int nativeAudio(long host, int token, boolean allowed);
    private static native byte[] nativeCopy(long host);
    private static native long nativeAttachmentSession(long host);
    private static native void nativeSubmit(long host);
    private static native void nativeEdit(long host, int field, byte[] value, int cursor);
    private static native byte[] nativeSnapshot(long host, boolean force);
    // Private commands shared only with android_host.cpp.
    private static final int QUERY_BACK = 0, BEGIN_BACK = 1, UPDATE_BACK = 2, CANCEL_BACK = 3,
            COMMIT_BACK = 4, SUSPEND_BACK = 5, TRIM_LAYERS = 6;
    private static native boolean nativeBack(long host, int phase, float progress);
    private static native void nativeDestroy(long host);

    private ChatSurface chat;
    private boolean active;

    @Override protected void onResume() {
        super.onResume();
        active = true;
        audio.resume();
        chat.resumed = true;
        if (chat.attached) chat.frames.start();
    }

    @Override protected void onPause() {
        active = false;
        chat.stopBack();
        audio.pause();
        chat.frames.stop();
        super.onPause();
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        byte[] preferences = new File(getFilesDir(), "settings.json").getAbsolutePath()
                .getBytes(StandardCharsets.UTF_8);
        chat = new ChatSurface(nativeCreate(TelemojiAssets.readDemo(this),
                                            TelemojiAssets.installEmojiFont(this), preferences));
        audio = new VoiceAccess(this, 724, (token, allowed) -> {
            if (chat.host == 0) return;
            nativeAudio(chat.host, token, allowed);
            chat.frames.request();
        });
        FrameLayout root = new FrameLayout(this);
        root.setBackgroundColor(0xff1b283a);
        root.addView(chat, new FrameLayout.LayoutParams(-1, -1));
        if (Build.VERSION.SDK_INT >= 30) {
            getWindow().setDecorFitsSystemWindows(false);
            root.setOnApplyWindowInsetsListener((view, insets) -> {
                Insets bounds = insets.getInsets(WindowInsets.Type.systemBars()
                        | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
                view.setPadding(bounds.left, bounds.top, bounds.right, bounds.bottom);
                return WindowInsets.CONSUMED;
            });
        }
        setContentView(root);
    }

    @Override public void onBackStarted(float progress, boolean fromRight) {
        // Both edges reveal the same chat list in stack order.
        dispatchBack(BEGIN_BACK, progress);
    }

    @Override public void onBackProgressed(float progress) { dispatchBack(UPDATE_BACK, progress); }

    @Override public void onBackCancelled() { dispatchBack(CANCEL_BACK, 0); }

    @Override public void onBackInvoked() { dispatchBack(COMMIT_BACK, 1); }

    private void dispatchBack(int phase, float progress) {
        if (!active || !chat.attached) return;
        if (!nativeBack(chat.host, phase, progress)) return;
        if (phase == BEGIN_BACK && android.animation.ValueAnimator.areAnimatorsEnabled())
            chat.frames.requestInteraction();
        else
            chat.frames.request();
    }

    @Override public void onBackPressed() {
        if (chat != null && chat.attached && nativeBack(chat.host, COMMIT_BACK, 1)) {
            chat.frames.request();
            return;
        }
        super.onBackPressed();
    }

    @Override public void onTrimMemory(int level) {
        super.onTrimMemory(level);
        if (chat != null && chat.attached) nativeBack(chat.host, TRIM_LAYERS, 0);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (attachments == null || !attachments.onActivityResult(requestCode, resultCode, data))
            super.onActivityResult(requestCode, resultCode, data);
    }

    @Override public void onRequestPermissionsResult(int code, String[] permissions, int[] results) {
        super.onRequestPermissionsResult(code, permissions, results);
        audio.permissionResult(code, results);
    }

    @Override protected void onStop() {
        audio.stop();
        super.onStop();
    }

    @Override protected void onDestroy() {
        if (attachments != null) attachments.close();
        if (chat != null) chat.close();
        super.onDestroy();
    }

    private final class ChatSurface extends SurfaceView implements SurfaceHolder.Callback {
        private static final int COMPOSER = 2;
        private final Editable text = new SpannableStringBuilder();
        private int field = -1;
        private int pointer = -1;
        private long host;
        private boolean attached, resumed = true;
        private final DisplayFrames frames = new DisplayFrames(this, this::drawFrame);

        private final BackGesture back = new BackGesture(TelemojiActivity.this, TelemojiActivity.this);

        private final Runnable longPress = () -> {
            if (active && attached && pointer >= 0 && nativeLongPress(host)) {
                DeviceServices.longPress(this);
                frames.request();
            }
        };

        private void stopBack() {
            removeCallbacks(longPress);
            pointer = -1;
            back.setEnabled(false);
            if (attached) nativeBack(host, SUSPEND_BACK, 0);
        }

        ChatSurface(long host) {
            super(TelemojiActivity.this);
            this.host = host;
            setFocusableInTouchMode(true);
            getHolder().setFormat(PixelFormat.RGBA_8888);
            getHolder().addCallback(this);
        }

        private int drawFrame(long time, float hz, boolean limited, double elapsed) {
            if (!attached) return -1;
            int delay = nativeDraw(host, hz, elapsed, time, resumed,
                    !android.animation.ValueAnimator.areAnimatorsEnabled());
            resumed = false;
            back.setEnabled(active && nativeBack(host, QUERY_BACK, 0));
            syncEditor(false);
            if (audio.busy()) audio.update(nativeAudio(host, 0, false));
            return delay;
        }

        @Override public void surfaceCreated(SurfaceHolder holder) {
            nativeSurface(host, holder.getSurface(), density(), 0, 0, DisplayFrames.profiling());
            if (attachments == null) {
                attachments = new Attachments(TelemojiActivity.this, nativeAttachmentSession(host),
                                              723, frames::request);
                if (BuildConfig.EMBEDDED_CAMERA)
                    attachments.setCameraActivity("org.guikits.preview.PreviewActivity");
            }
            attached = true;
            resumed = true;
            if (active) frames.start();
        }

        @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
            if (attached && width > 0 && height > 0)
                nativeSurface(host, holder.getSurface(), density(), width, height, false);
            if (active && attached) frames.start();
        }

        @Override public void surfaceDestroyed(SurfaceHolder holder) {
            stopSurface();
        }

        private void stopSurface() {
            if (!attached) return;
            stopBack();
            frames.stop();
            nativeSurface(host, null, density(), 0, 0, false);
            attached = false;
            pointer = -1;
        }

        private float density() { return getResources().getDisplayMetrics().density; }

        @Override public boolean onTouchEvent(MotionEvent event) {
            if (!attached) return false;
            frames.request();
            switch (event.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    pointer = event.getPointerId(0);
                    sendPointer(event, 0, 0);
                    removeCallbacks(longPress);
                    postDelayed(longPress, ViewConfiguration.getLongPressTimeout());
                    break;
                case MotionEvent.ACTION_MOVE:
                    int index = event.findPointerIndex(pointer);
                    if (index >= 0) sendPointer(event, index, 1);
                    break;
                case MotionEvent.ACTION_POINTER_DOWN:
                    removeCallbacks(longPress);
                    break;
                case MotionEvent.ACTION_POINTER_UP:
                case MotionEvent.ACTION_UP:
                    int released = event.getActionIndex();
                    if (event.getPointerId(released) == pointer) {
                        removeCallbacks(longPress);
                        sendPointer(event, released, 2);
                        pointer = -1;
                        syncEditor(true);
                        attachments.dispatch();
                        audio.update(nativeAudio(host, 0, false));
                        byte[] copy = nativeCopy(host);
                        if (copy != null) DeviceServices.copy(getContext(),
                                new String(copy, StandardCharsets.UTF_8));
                    }
                    break;
                case MotionEvent.ACTION_CANCEL:
                    removeCallbacks(longPress);
                    nativePointer(host, 3, 0, 0, 0);
                    pointer = -1;
                    break;
                default:
                    break;
            }
            return true;
        }

        private void sendPointer(MotionEvent event, int index, int phase) {
            float scale = density();
            if (nativePointer(host, phase, event.getX(index) / scale, event.getY(index) / scale,
                    event.getEventTime() - event.getDownTime()))
                DeviceServices.selection(this);
        }

        private void syncEditor(boolean tapped) {
            byte[] snapshot = nativeSnapshot(host, tapped);
            if (snapshot == null) return;
            int next = snapshot[0] - 1;
            String value = new String(snapshot, 1, snapshot.length - 1, StandardCharsets.UTF_8);
            boolean changed = field != next;
            field = next;
            InputMethodManager keyboard = getSystemService(InputMethodManager.class);
            if (field >= 0) {
                if (changed || !value.contentEquals(text)) {
                    BaseInputConnection.removeComposingSpans(text);
                    text.replace(0, text.length(), value);
                    Selection.setSelection(text, text.length());
                    requestFocus();
                    keyboard.restartInput(this);
                }
                if (changed || tapped) keyboard.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT);
            } else if (changed) {
                keyboard.hideSoftInputFromWindow(getWindowToken(), 0);
            }
        }

        @Override public boolean onCheckIsTextEditor() { return field >= 0; }

        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            if (field < 0 || !attached || host == 0) return null;
            final int editor = field;
            info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_SENTENCES;
            info.imeOptions = editor == COMPOSER ? EditorInfo.IME_ACTION_SEND
                    : nativePollHasNext(host) ? EditorInfo.IME_ACTION_NEXT : EditorInfo.IME_ACTION_DONE;
            info.imeOptions |= EditorInfo.IME_FLAG_NO_EXTRACT_UI;
            info.initialSelStart = Selection.getSelectionStart(text);
            info.initialSelEnd = Selection.getSelectionEnd(text);
            return new BaseInputConnection(this, true) {
                @Override public Editable getEditable() { return text; }
                @Override public boolean commitText(CharSequence value, int cursor) {
                    return editor == field && publish(super.commitText(value, cursor));
                }
                @Override public boolean setComposingText(CharSequence value, int cursor) {
                    return editor == field && publish(super.setComposingText(value, cursor));
                }
                @Override public boolean deleteSurroundingText(int before, int after) {
                    return editor == field && publish(super.deleteSurroundingText(before, after));
                }
                @Override public boolean deleteSurroundingTextInCodePoints(int before, int after) {
                    return editor == field && publish(super.deleteSurroundingTextInCodePoints(before, after));
                }
                @Override public boolean performEditorAction(int action) {
                    if (editor != field || !attached) return false;
                    finishComposingText();
                    nativeSubmit(host);
                    frames.request();
                    syncEditor(false);
                    if (action == EditorInfo.IME_ACTION_DONE)
                        getSystemService(InputMethodManager.class).hideSoftInputFromWindow(getWindowToken(), 0);
                    return true;
                }
            };
        }

        @Override public boolean onKeyDown(int code, KeyEvent event) {
            if (field < 0) return super.onKeyDown(code, event);
            if (code == KeyEvent.KEYCODE_ENTER && attached) {
                nativeSubmit(host);
                frames.request();
                syncEditor(false);
                return true;
            }
            int a = Math.max(0, Selection.getSelectionStart(text));
            int b = Math.max(0, Selection.getSelectionEnd(text));
            int start = Math.min(a, b);
            int end = Math.max(a, b);
            if (code == KeyEvent.KEYCODE_DEL) {
                if (start == end && start > 0) start = Character.offsetByCodePoints(text, start, -1);
                text.delete(start, end);
                Selection.setSelection(text, start);
                return publish(true);
            }
            int character = event.getUnicodeChar();
            if (!Character.isValidCodePoint(character) || Character.isISOControl(character))
                return super.onKeyDown(code, event);
            String value = new String(Character.toChars(character));
            text.replace(start, end, value);
            Selection.setSelection(text, start + value.length());
            return publish(true);
        }

        private boolean publish(boolean changed) {
            if (changed && attached && field >= 0) {
                String value = text.toString();
                int cursor = Math.max(0, Selection.getSelectionEnd(text));
                frames.request();
                nativeEdit(host, field, value.getBytes(StandardCharsets.UTF_8),
                           value.substring(0, cursor).getBytes(StandardCharsets.UTF_8).length);
            }
            return changed;
        }

        private void close() {
            getHolder().removeCallback(this);
            stopSurface();
            nativeDestroy(host);
            host = 0;
        }
    }
}
