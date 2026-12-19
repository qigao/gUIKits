package org.guikits.preview;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.TextView;

// Each native style contains foreground, background, text size and enabled state.
abstract class CameraPanel extends ViewGroup {
    final View[] parts;
    final int[] appearance, bounds;
    final TextView title, status;
    private final int rootCount;

    CameraPanel(Context context, View stage, int header, int rootCount, int count) {
        super(context);
        this.rootCount = rootCount;
        parts = new View[count];
        appearance = new int[4 * count + 1];
        bounds = new int[4 * count];
        title = new TextView(context);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        if (android.os.Build.VERSION.SDK_INT >= 28) title.setAccessibilityHeading(true);
        addView(parts[header] = title);
        addView(parts[header + 2] = stage);
        status = new TextView(context);
        status.setAccessibilityLiveRegion(ACCESSIBILITY_LIVE_REGION_POLITE);
        addView(parts[header + 1] = status);
        setOnApplyWindowInsetsListener((v, insets) -> {
            v.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                    insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            return insets;
        });
    }

    final void paint(int i, int lines) {
        TextView text = (TextView) parts[i];
        text.setTextColor(appearance[i * 4]);
        text.setEnabled(appearance[i * 4 + 3] != 0);
        text.setIncludeFontPadding(false);
        text.setMaxLines(lines);
        text.setEllipsize(TextUtils.TruncateAt.END);
        text.setAutoSizeTextTypeUniformWithConfiguration(11, appearance[i * 4 + 2], 1,
                TypedValue.COMPLEX_UNIT_SP);
        if (text instanceof android.widget.CompoundButton) return;
        text.setGravity(Gravity.CENTER);
        if (text instanceof Button button) {
            button.setAllCaps(false);
            button.setMinWidth(0);
            button.setMinHeight(0);
            button.setStateListAnimator(null);
            GradientDrawable pill = new GradientDrawable();
            pill.setColor(appearance[i * 4 + 1]);
            pill.setCornerRadius(dp(32));
            button.setBackground(new RippleDrawable(ColorStateList.valueOf(0x33ffffff), pill, null));
        }
        text.setPadding(dp(4), 0, dp(4), 0);
    }

    final int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    final void measurePart(int i) {
        int offset = i * 4;
        int x = bounds[offset], y = bounds[offset + 1];
        int right = dp(x + bounds[offset + 2]), bottom = dp(y + bounds[offset + 3]);
        parts[i].measure(MeasureSpec.makeMeasureSpec(right - dp(x), MeasureSpec.EXACTLY),
                MeasureSpec.makeMeasureSpec(bottom - dp(y), MeasureSpec.EXACTLY));
    }

    final void placePart(int i, int left, int top) {
        View part = parts[i];
        int x = left + dp(bounds[i * 4]);
        int y = top + dp(bounds[i * 4 + 1]);
        part.layout(x, y, x + part.getMeasuredWidth(), y + part.getMeasuredHeight());
    }

    abstract void measureFrames(int width, int height, int scale);

    @Override protected void onMeasure(int widthSpec, int heightSpec) {
        int width = MeasureSpec.getSize(widthSpec), height = MeasureSpec.getSize(heightSpec);
        setMeasuredDimension(width, height);
        float density = getResources().getDisplayMetrics().density;
        int w = Math.max(0, width - getPaddingLeft() - getPaddingRight());
        int h = Math.max(0, height - getPaddingTop() - getPaddingBottom());
        measureFrames((int) (w / density), (int) (h / density),
                Math.round(100 * getResources().getConfiguration().fontScale));
        for (int i = 0; i < rootCount; i++) measurePart(i);
    }

    @Override protected void onLayout(boolean changed, int l, int t, int r, int b) {
        for (int i = 0; i < rootCount; i++) placePart(i, getPaddingLeft(), getPaddingTop());
        title.setImportantForAccessibility(title.getHeight() == 0
                ? IMPORTANT_FOR_ACCESSIBILITY_NO : IMPORTANT_FOR_ACCESSIBILITY_AUTO);
    }
}
