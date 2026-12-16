package org.guikits.telemoji;

import android.content.Context;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;

final class TelemojiAssets {
    private TelemojiAssets() {}

    static byte[] readDemo(Context context) {
        try (InputStream input = context.getAssets().open("demo-data.json");
             ByteArrayOutputStream output = new ByteArrayOutputStream()) {
            copy(input, output);
            return output.toByteArray();
        } catch (IOException error) {
            throw new IllegalStateException("Telemoji demo data is missing", error);
        }
    }

    static byte[] installEmojiFont(Context context) {
        String name = "TelemojiEmoji64.ttf";
        File font = new File(context.getCacheDir(), name);
        try (InputStream input = context.getAssets().open(name);
             FileOutputStream output = new FileOutputStream(font)) {
            copy(input, output);
            return font.getAbsolutePath().getBytes(StandardCharsets.UTF_8);
        } catch (IOException error) {
            throw new IllegalStateException("Telemoji emoji font is missing", error);
        }
    }

    private static void copy(InputStream input, OutputStream output) throws IOException {
        byte[] buffer = new byte[16384];
        for (int size; (size = input.read(buffer)) != -1;) output.write(buffer, 0, size);
    }
}
