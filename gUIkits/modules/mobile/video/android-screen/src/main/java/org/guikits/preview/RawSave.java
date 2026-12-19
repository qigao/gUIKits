package org.guikits.preview;

import java.io.IOException;
import java.io.OutputStream;
import org.guikits.mobile.DngPhoto;

// A picker result is tied to a particular capture and edit snapshot.
final class RawSave {
    final DngPhoto original;
    final boolean png;
    private final RawNegative negative;
    private final float[] edits;

    RawSave(DngPhoto original, RawNegative negative, float[] edits) {
        this.original = original;
        this.negative = negative;
        this.png = negative != null;
        this.edits = png ? edits.clone() : null;
    }

    void writeTo(OutputStream out) throws IOException {
        if (png) negative.writePng(out, edits);
        else original.writeTo(out);
    }
}
