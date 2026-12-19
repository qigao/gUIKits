package org.guikits.preview;

import android.content.res.Configuration;
import android.graphics.Rect;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

// Measure the production views offscreen. Insets, font size and dimensions
// belong to the test view, never the user's system settings.
final class PreviewLayoutTest {
    static void check(PreviewActivity host) {
        for (float scale : new float[]{1f, 1.6f}) {
            check(host, 280, 480, false, scale);
            check(host, 412, 812, false, scale);
            check(host, 844, 390, true, scale);
            check(host, 612, 240, true, scale);
            check(host, 768, 1024, false, scale);
        }
    }

    private static void check(PreviewActivity host, int width, int height, boolean side, float scale) {
        Configuration config = new Configuration(host.getResources().getConfiguration());
        config.fontScale = scale;
        var context = host.createConfigurationContext(config);
        View stage = new View(context);
        PreviewPanel panel = new PreviewPanel(context, stage);
        int left = host.dp(23), top = host.dp(15), right = host.dp(11), bottom = host.dp(18);
        panel.setPadding(left, top, right, bottom);
        int w = host.dp(width) + left + right, h = host.dp(height) + top + bottom;
        Rect safe = new Rect(left, top, w - right, h - bottom);
        Rect original = null;
        String size = width + "x" + height + " at " + scale;
        for (boolean editing : new boolean[]{false, true, false}) {
            panel.editing(editing);
            if (editing) {
                for (int i = PreviewPanel.EXPOSURE; i < PreviewPanel.SLIDER; i++)
                    panel.button(i).setText(PreviewPanel.label(i) + " -100");
            }
            panel.status.setText(editing ? RawEditor.dimensions(4080, 3072, 25000 * 1024) +
                    "\nGPU · HLG 10-bit · Approx. color" :
                    "HLG chart  /  BT.2020 HLG 10-bit");
            panel.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY),
                    View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
            panel.layout(0, 0, w, h);
            Rect frame = new Rect(), tray = new Rect();
            stage.getHitRect(frame);
            panel.scroll.getHitRect(tray);
            if (!safe.contains(frame) || !safe.contains(tray) || frame.isEmpty() || tray.isEmpty() ||
                    (side ? frame.right > tray.left : frame.bottom > tray.top) ||
                    (original != null && !original.equals(frame))) throw new AssertionError("stage " + size);
            original = frame;
            var status = panel.status.getLayout();
            if (status == null || status.getLineCount() == 0 ||
                    status.getEllipsisCount(status.getLineCount() - 1) != 0)
                throw new AssertionError("clipped status at " + size);
            ViewGroup tools = editing ? panel.edit : panel.capture;
            if (panel.scroll.getChildAt(0) != tools || panel.scroll.getScrollY() != 0)
                throw new AssertionError("wrong tray or stale scroll " + size);
            for (int i = 0; i < tools.getChildCount(); i++) {
                View item = tools.getChildAt(i);
                if (item.getWidth() < host.dp(48) - 1 || item.getHeight() < host.dp(48) - 1 ||
                        item.getLeft() < 0 || item.getRight() > tools.getWidth() ||
                        item.getBottom() > tools.getHeight())
                    throw new AssertionError("tool " + i + " outside " + size);
                if (item instanceof TextView text) {
                    var lines = text.getLayout();
                    if (lines == null || lines.getLineCount() == 0 ||
                            lines.getEllipsisCount(lines.getLineCount() - 1) > 0)
                        throw new AssertionError("clipped " + text.getText() + " at " + size);
                }
            }
            panel.scroll.scrollTo(0, tools.getHeight());
            View last = tools.getChildAt(tools.getChildCount() - 1);
            if (last.getBottom() > panel.scroll.getScrollY() + tray.height())
                throw new AssertionError("last control unreachable " + size);
            if (height == 240 && panel.scroll.getScrollY() == 0)
                throw new AssertionError("short viewport did not scroll");
        }
    }
}
