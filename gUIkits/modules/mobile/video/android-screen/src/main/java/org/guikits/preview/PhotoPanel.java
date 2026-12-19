package org.guikits.preview;

import android.content.Context;
import android.view.View;
import android.widget.Button;
import android.widget.TextView;
import java.util.function.IntConsumer;

final class PhotoPanel extends CameraPanel {
    private static final int TITLE = 4, STATUS = 5, STAGE = 6, COUNT = 7;
    private static native String label(int state, int part);
    private static native void styles(int state, int[] output);
    private static native void frames(int state, int width, int height, int scale, int[] output);
    private int state;

    PhotoPanel(Context context, View stage, IntConsumer action) {
        super(context, stage, TITLE, COUNT, COUNT);
        for (int slot = 0; slot < TITLE; slot++) {
            int event = slot;
            Button control = new Button(context);
            control.setOnClickListener(v -> action.accept(event));
            addView(parts[slot] = control);
        }
        status.setText(label(state, STATUS));
        show(state);
    }

    void show(int next) {
        state = next;
        styles(state, appearance);
        setBackgroundColor(appearance[COUNT * 4]);
        parts[STAGE].setBackgroundColor(appearance[STAGE * 4 + 1]);
        for (int i = 0; i < STAGE; i++) {
            TextView text = (TextView) parts[i];
            String value = label(state, i);
            if (i != STATUS) text.setText(value);
            text.setVisibility(value == null ? GONE : VISIBLE);
            if (value != null) paint(i, i == STATUS ? 2 : 1);
        }
        requestLayout();
    }

    @Override void measureFrames(int width, int height, int scale) {
        frames(state, width, height, scale, bounds);
    }
}
