package org.guikits.preview;

import android.content.Context;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.TextView;

// The preview and status remain fixed. Only the mounted tray scrolls.
final class PreviewPanel extends CameraPanel {
    // PreviewLayout::Part order.
    static final int TITLE = 0, STATUS = 1, STAGE = 2, TRAY = 3, PREVIEW = 4, TONE_MAP = 11,
            EXPOSURE = 12, SLIDER = 16, HDR = 17, CLEAR = 18, RESET = 19, DNG = 20, PNG = 21, COUNT = 22;
    static native String label(int part);
    private static native void styles(int[] output);
    private static native int frames(int width, int height, int scale, int[] output);
    final ScrollView scroll;
    final ViewGroup capture, edit;
    private int contentHeight;

    PreviewPanel(Context context, View stage) {
        super(context, stage, TITLE, PREVIEW, COUNT);
        styles(appearance);
        setBackgroundColor(appearance[COUNT * 4]);
        stage.setBackgroundColor(appearance[STAGE * 4 + 1]);
        title.setText(label(TITLE));
        status.setText(label(STATUS));
        paint(TITLE, 1);
        paint(STATUS, 3);
        scroll = new ScrollView(context);
        scroll.setClipToPadding(true);
        addView(parts[TRAY] = scroll);
        capture = new Tools(context, PREVIEW, EXPOSURE);
        edit = new Tools(context, EXPOSURE, COUNT);
        editing(false);
    }

    Button button(int part) { return (Button) parts[part]; }

    void editing(boolean active) {
        View tools = active ? edit : capture;
        if (tools.getParent() == scroll) return;
        scroll.removeAllViews();
        scroll.addView(tools);
        scroll.scrollTo(0, 0);
        title.setText(active ? "RAW editor" : label(TITLE));
    }

    @Override void measureFrames(int width, int height, int scale) {
        contentHeight = dp(frames(width, height, scale, bounds));
    }

    private final class Tools extends ViewGroup {
        private final int first, end;

        Tools(Context context, int first, int end) {
            super(context);
            this.first = first;
            this.end = end;
            for (int i = first; i < end; i++) {
                if (i == SLIDER) {
                    addView(parts[i] = new SeekBar(context));
                } else {
                    TextView text = i == TONE_MAP || i == HDR ? new CheckBox(context) : new Button(context);
                    addView(parts[i] = text);
                    text.setText(label(i));
                    paint(i, 2);
                }
            }
        }

        @Override protected void onMeasure(int widthSpec, int heightSpec) {
            setMeasuredDimension(MeasureSpec.getSize(widthSpec), contentHeight);
            for (int i = first; i < end; i++) measurePart(i);
        }

        @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
            for (int i = first; i < end; i++) placePart(i, 0, 0);
        }
    }
}
