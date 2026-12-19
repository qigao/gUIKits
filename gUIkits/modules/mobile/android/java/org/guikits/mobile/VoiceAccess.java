package org.guikits.mobile;

import android.Manifest;
import android.app.Activity;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.os.Build;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;

// Foreground voice notes. PCM stays entirely in the native device module.
public final class VoiceAccess {
    public interface Decision { void apply(int token, boolean allowed); }

    private final Activity host;
    private final AudioManager manager;
    private final int code;
    private final Decision decision;
    private AudioFocusRequest focus;
    private int token, pending;
    private boolean active, monitoring;
    private final BroadcastReceiver route = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction())) stop();
        }
    };

    public VoiceAccess(Activity host, int code, Decision decision) {
        this.host = host;
        this.code = code;
        this.decision = decision;
        manager = host.getSystemService(AudioManager.class);
    }

    public void resume() {
        active = true;
        if (token != 0 && focus == null && pending == 0) acquire();
    }

    public void pause() {
        active = false;
        if (focus != null) update(0);
    }

    public void stop() {
        int previous = token;
        update(0);
        if (previous != 0) decision.apply(previous, false);
    }

    public boolean busy() { return token != 0; }

    public void update(int next) {
        if (next == token) return;
        token = next;
        if (monitoring) {
            host.unregisterReceiver(route);
            monitoring = false;
        }
        if (focus != null) {
            manager.abandonAudioFocusRequest(focus);
            focus = null;
        }
        if (active && token != 0 && pending == 0) acquire();
    }

    public boolean permissionResult(int requestCode, int[] results) {
        if (requestCode != code) return false;
        int requested = pending;
        pending = 0;
        if (requested != 0 && requested == token && !DeviceServices.granted(results)) stop();
        else if (active && token != 0 && focus == null) acquire();
        return true;
    }

    private void acquire() {
        int requested = token;
        try {
            if (requested > 0 && !DeviceServices.request(host, Manifest.permission.RECORD_AUDIO, code)) {
                pending = requested;
                return;
            }
            focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN_TRANSIENT)
                    .setAudioAttributes(new AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_MEDIA)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build())
                    .setWillPauseWhenDucked(true)
                    .setOnAudioFocusChangeListener(change -> {
                        if (change < 0 && token == requested) stop();
                    }).build();
            if (manager.requestAudioFocus(focus) != AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
                stop();
                return;
            }
            IntentFilter filter = new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
            if (Build.VERSION.SDK_INT >= 33)
                host.registerReceiver(route, filter, Context.RECEIVER_NOT_EXPORTED);
            else host.registerReceiver(route, filter);
            monitoring = true;
        } catch (RuntimeException unavailable) {
            stop();
            return;
        }
        decision.apply(requested, true);
    }
}
