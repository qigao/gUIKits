package org.guikits.telemoji;

import android.app.Activity;
import android.content.Intent;
import android.media.session.PlaybackState;
import android.net.Uri;

import org.guikits.mobile.MusicService;

import java.io.File;
import java.io.FileOutputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;

// This variant intentionally cannot open the microphone.
public final class PlaybackProbe extends MusicService {
    private static final LinkedBlockingQueue<Integer> states = new LinkedBlockingQueue<>();
    @Override protected void onPlaybackState(int state) { states.offer(state); }
    @Override public void onDestroy() {
        super.onDestroy();
        states.offer(PlaybackState.STATE_NONE);
    }

    private static void expect(int state) throws Exception {
        Integer actual = states.poll(6, TimeUnit.SECONDS);
        if (actual == null || actual != state)
            throw new AssertionError("Expected playback state " + state + ", got " + actual);
    }

    static void check(Activity activity) throws Exception {
        states.clear();
        File wav = new File(activity.getCacheDir(), "silence.wav");
        Intent service = new Intent(activity, PlaybackProbe.class);
        try {
            int bytes = 48000 * 2 * 2;
            ByteBuffer data = ByteBuffer.allocate(44 + bytes).order(ByteOrder.LITTLE_ENDIAN);
            data.putInt(0x46464952).putInt(bytes + 36).putInt(0x45564157).putInt(0x20746d66)
                    .putInt(16).putShort((short) 1).putShort((short) 1).putInt(48000).putInt(96000)
                    .putShort((short) 2).putShort((short) 16).putInt(0x61746164).putInt(bytes);
            try (FileOutputStream out = new FileOutputStream(wav)) { out.write(data.array()); }
            activity.startForegroundService(new Intent(service).setData(Uri.fromFile(wav)));
            expect(PlaybackState.STATE_BUFFERING);
            expect(PlaybackState.STATE_PLAYING);
            activity.startService(new Intent(service).setAction(TOGGLE));
            expect(PlaybackState.STATE_PAUSED);
            activity.startService(new Intent(service).setAction(TOGGLE));
            expect(PlaybackState.STATE_PLAYING);
            java.util.concurrent.FutureTask<Boolean> background =
                    new java.util.concurrent.FutureTask<>(() -> activity.moveTaskToBack(true));
            activity.runOnUiThread(background);
            if (!background.get(1, TimeUnit.SECONDS)) throw new AssertionError("Cannot background task");
            expect(PlaybackState.STATE_STOPPED);
            if (activity.hasWindowFocus()) throw new AssertionError("Player did not finish in background");
            expect(PlaybackState.STATE_NONE);
        } finally {
            activity.stopService(service);
            wav.delete();
        }
    }
}
