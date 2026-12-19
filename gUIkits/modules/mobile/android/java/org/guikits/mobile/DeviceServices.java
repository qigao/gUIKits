package org.guikits.mobile;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.content.pm.PackageManager;
import android.view.HapticFeedbackConstants;
import android.view.View;

public final class DeviceServices {
    private DeviceServices() {}

    // A false return means that the Activity will receive a permission result.
    public static boolean request(Activity host, String permission, int code) {
        if (host.checkSelfPermission(permission) == PackageManager.PERMISSION_GRANTED) return true;
        host.requestPermissions(new String[]{permission}, code);
        return false;
    }

    public static boolean granted(int[] results) {
        return results.length == 1 && results[0] == PackageManager.PERMISSION_GRANTED;
    }

    public static void copy(Context context, String text) {
        context.getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("", text));
    }

    public static void longPress(View view) {
        view.performHapticFeedback(HapticFeedbackConstants.LONG_PRESS);
    }

    public static void selection(View view) {
        view.performHapticFeedback(HapticFeedbackConstants.CLOCK_TICK);
    }
}
