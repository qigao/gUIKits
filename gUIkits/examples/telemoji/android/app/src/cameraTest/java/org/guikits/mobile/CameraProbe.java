package org.guikits.mobile;

import android.app.Activity;
import android.content.Intent;
import java.io.File;
import java.io.IOException;

public final class CameraProbe {
    public static Intent intent(Activity host, File file, String screen) {
        return Attachments.cameraIntent(host, file, screen);
    }

    public static String thumbnail(File jpeg) throws IOException {
        return Attachments.thumbnail(jpeg);
    }
}
