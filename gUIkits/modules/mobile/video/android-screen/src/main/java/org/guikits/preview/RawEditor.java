package org.guikits.preview;

import android.graphics.Bitmap;
import android.os.Handler;
import android.os.Looper;
import android.view.View;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.ImageView;
import android.widget.SeekBar;
import android.widget.TextView;
import java.util.Locale;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import org.guikits.mobile.DngPhoto;

// UI owner. At most one render is in flight and one newer slider
// position is pending. The worker never needs the original DNG.
final class RawEditor {
    private static final ExecutorService renderer = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());
    private final ImageView photo;
    private final PreviewActivity host;
    private final TextView status;
    private final CheckBox hdr;
    private final String[] names = new String[4];
    private final Button[] tabs = new Button[names.length];
    private final int[] values = new int[names.length];
    private int selected, session;
    private boolean cpu;
    private String dimensions;
    private final PreviewPanel root;
    private final SeekBar slider;
    private final Button reset, png;
    private RawSave retry;
    final View panel;
    private DngPhoto original;
    private RawThumbnail thumbnail;
    private int revision;
    private boolean rendering;

    RawEditor(PreviewActivity host, ImageView photo, PreviewPanel root, Runnable close) {
        this.host = host;
        this.photo = photo;
        this.status = root.status;
        this.root = root;
        panel = root.edit;
        for (int i = 0; i < tabs.length; ++i) {
            int tool = i;
            tabs[i] = root.button(PreviewPanel.EXPOSURE + i);
            names[i] = tabs[i].getText().toString();
            tabs[i].setOnClickListener(v -> select(tool));
        }
        slider = (SeekBar) root.parts[PreviewPanel.SLIDER];
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(SeekBar bar, int value, boolean user) {
                if (!user) return;
                values[selected] = value - bar.getMax() / 2;
                labels();
                update();
            }
            public void onStartTrackingTouch(SeekBar slider) {}
            public void onStopTrackingTouch(SeekBar slider) {}
        });
        hdr = (CheckBox) root.parts[PreviewPanel.HDR];
        hdr.setOnCheckedChangeListener((v, checked) -> {
            if (thumbnail != null && hdr.isEnabled()) update();
        });
        root.button(PreviewPanel.CLEAR).setOnClickListener(v -> close.run());
        reset = root.button(PreviewPanel.RESET);
        reset.setOnClickListener(v -> reset());
        root.button(PreviewPanel.DNG).setOnClickListener(v -> {
            if (original != null) host.saveRaw(new RawSave(original, null, null));
        });
        png = root.button(PreviewPanel.PNG);
        png.setOnClickListener(v -> {
            if (retry != null) host.saveRaw(retry);
            else if (thumbnail != null && thumbnail.negative != null)
                host.saveRaw(new RawSave(original, thumbnail.negative, edits()));
        });
    }

    private void select(int index) {
        selected = index;
        slider.setContentDescription(names[index]);
        slider.setMax(index == 0 ? 60 : 40);
        slider.setProgress(values[index] + slider.getMax() / 2);
        labels();
    }

    private void labels() {
        for (int i = 0; i < tabs.length; ++i) {
            tabs[i].setText(i == 0 ? String.format(Locale.ROOT, "EV %+.1f", values[i] / 10f)
                    : String.format(Locale.ROOT, "%s %+d", names[i], values[i] * 5));
            tabs[i].setSelected(selected == i);
            tabs[i].setTextColor(selected == i ? 0xffaaf1ce : 0xffebf2f6);
        }
    }

    static String dimensions(int width, int height, int bytes) {
        return width + "×" + height + " · " + (bytes / 1024) + " KiB";
    }

    void show(DngPhoto file, RawThumbnail linear) {
        clear();
        original = file;
        hdr.setChecked(host.bindRaw(linear != null));
        hdr.setEnabled(linear != null && host.supportsHlg());
        thumbnail = linear;
        photo.setImageDrawable(null);
        photo.setVisibility(View.VISIBLE);
        root.editing(true);
        dimensions = dimensions(file.width, file.height, file.size());
        status.setText(dimensions + (linear == null ? "\nPreview unavailable" : "\nDeveloping…"));
        slider.setEnabled(linear != null);
        for (Button tab : tabs) tab.setEnabled(linear != null);
        reset.setEnabled(linear != null);
        png.setEnabled(linear != null && linear.negative != null);
        reset();
    }

    void retry(RawSave job) {
        show(job.original, null);
        if (job.png) {
            retry = job;
            png.setEnabled(true);
        }
    }

    void clear() {
        retry = null;
        ++session;
        rendering = false;
        cpu = false;
        original = null;
        thumbnail = null;
        root.editing(false);
    }

    private void reset() {
        java.util.Arrays.fill(values, 0);
        select(0);
        update();
    }

    void resize() {
        if (thumbnail != null && !cpu) update();
    }

    private float[] edits() {
        return new float[]{values[0] / 10f, values[1] / 20f, values[2] / 20f, values[3] / 20f};
    }

    private void update() {
        ++revision;
        if (thumbnail == null || rendering) return;
        rendering = true;
        RawThumbnail source = thumbnail;
        int id = revision, scope = session;
        float[] edits = edits();
        if (!cpu) {
            host.drawRaw(source, edits, hdr.isChecked(), output -> {
                if (scope != session) return;
                if (output != 0) {
                    complete(id, null, output);
                    return;
                }
                cpu = true;
                hdr.setEnabled(false);
                hdr.setChecked(false);
                rendering = false;
                update();
            });
            return;
        }
        renderer.execute(() -> {
            Bitmap result;
            try { result = source.develop(edits); }
            catch (RuntimeException error) { result = null; }
            Bitmap frame = result;
            main.post(() -> { if (scope == session) complete(id, frame, 0); });
        });
    }

    private void complete(int id, Bitmap frame, int output) {
        rendering = false;
        if (id != revision) { update(); return; }
        if (output == 1 && hdr.isChecked()) {
            hdr.setEnabled(false);
            hdr.setChecked(false);
        }
        photo.setImageBitmap(frame);
        photo.setVisibility(output == 0 ? View.VISIBLE : View.GONE);
        String mode = output == 2 ? "GPU · HLG 10-bit" : output == 1 ? "GPU · SDR" :
                frame != null ? "CPU · SDR" : "Preview unavailable";
        status.setText(dimensions + "\n" + mode + (thumbnail.hasTransform ? "" : " · Approx. color"));
    }
}
