package org.guikits.mobile;

import android.Manifest;
import android.annotation.SuppressLint;
import android.app.Activity;
import android.app.Application;
import android.media.AudioDeviceCallback;
import android.os.Bundle;
import android.content.pm.PackageManager;
import android.media.AudioAttributes;
import android.media.AudioDeviceInfo;
import android.media.AudioFocusRequest;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioRecord;
import android.media.AudioTrack;
import android.media.MediaRecorder;
import android.media.audiofx.AcousticEchoCanceler;
import android.os.Build;
import android.os.Looper;

import java.util.Collections;
import java.util.List;

// Lifecycle and routing on main. One transport worker polls read/write without
// blocking. A new start requires a new object so an old worker cannot resume.
public final class CallAudio implements AutoCloseable {
    private static final int RATE = 48000;
    private final Activity owner;
    private final AudioManager manager;
    private final Runnable interrupted;
    private AudioFocusRequest focus;
    private AudioRecord input;
    private AudioTrack output;
    private AcousticEchoCanceler echo;
    private boolean used, selected, changedMode;
    private int previousMode;
    private volatile boolean active;
    private boolean observing, monitoring;
    private int selectedId;
    private final AudioDeviceCallback devices = new AudioDeviceCallback() {
        @Override public void onAudioDevicesRemoved(AudioDeviceInfo[] removed) {
            for (AudioDeviceInfo info : removed) {
                if (selected && info.getId() == selectedId) interrupt();
            }
        }
    };
    private final Application.ActivityLifecycleCallbacks lifecycle =
            new Application.ActivityLifecycleCallbacks() {
        @Override public void onActivityPaused(Activity activity) {
            if (activity == owner) interrupt();
        }
        @Override public void onActivityCreated(Activity a, Bundle state) {}
        @Override public void onActivityStarted(Activity a) {}
        @Override public void onActivityResumed(Activity a) {}
        @Override public void onActivityStopped(Activity a) {}
        @Override public void onActivityDestroyed(Activity a) {}
        @Override public void onActivitySaveInstanceState(Activity a, Bundle state) {}
    };

    private void interrupt() {
        if (!active) return;
        close();
        interrupted.run();
    }

    public boolean active() { return active; }

    public CallAudio(Activity owner, Runnable interrupted) {
        this.owner = owner;
        this.interrupted = java.util.Objects.requireNonNull(interrupted);
        manager = owner.getSystemService(AudioManager.class);
    }

    private static void mainThread() {
        if (Looper.myLooper() != Looper.getMainLooper()) throw new IllegalStateException("Main thread required");
    }

    @SuppressLint("MissingPermission")
    public synchronized boolean start(boolean requireEchoCancellation) {
        mainThread();
        if (used || !owner.hasWindowFocus() || manager == null ||
                owner.checkSelfPermission(Manifest.permission.RECORD_AUDIO) != PackageManager.PERMISSION_GRANTED ||
                owner.checkSelfPermission(Manifest.permission.MODIFY_AUDIO_SETTINGS) != PackageManager.PERMISSION_GRANTED)
            return false;
        used = true;
        try {
            AudioAttributes speech = new AudioAttributes.Builder()
                    .setUsage(AudioAttributes.USAGE_VOICE_COMMUNICATION)
                    .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH).build();
            focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN_TRANSIENT)
                    .setAudioAttributes(speech).setWillPauseWhenDucked(true)
                    .setOnAudioFocusChangeListener(change -> {
                        if (change < 0) interrupt();
                    }).build();
            if (manager.requestAudioFocus(focus) != AudioManager.AUDIOFOCUS_REQUEST_GRANTED)
                return false;
            previousMode = manager.getMode();
            if (previousMode != AudioManager.MODE_NORMAL) return false;
            manager.setMode(AudioManager.MODE_IN_COMMUNICATION);
            changedMode = true;
            int in = AudioFormat.CHANNEL_IN_MONO, out = AudioFormat.CHANNEL_OUT_MONO;
            int pcm = AudioFormat.ENCODING_PCM_16BIT;
            int minIn = AudioRecord.getMinBufferSize(RATE, in, pcm);
            int minOut = AudioTrack.getMinBufferSize(RATE, out, pcm);
            if (minIn <= 0 || minOut <= 0) return false;
            input = new AudioRecord(MediaRecorder.AudioSource.VOICE_COMMUNICATION,
                    RATE, in, pcm, Math.max(3840, minIn));
            if (input.getState() != AudioRecord.STATE_INITIALIZED) return false;
            if (AcousticEchoCanceler.isAvailable()) {
                echo = AcousticEchoCanceler.create(input.getAudioSessionId());
                if (echo != null && !echo.getEnabled()) echo.setEnabled(true);
            }
            if (requireEchoCancellation && !echoEnabled()) return false;
            output = new AudioTrack.Builder().setAudioAttributes(speech)
                    .setAudioFormat(new AudioFormat.Builder().setSampleRate(RATE)
                            .setChannelMask(out).setEncoding(pcm).build())
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .setBufferSizeInBytes(Math.max(3840, minOut)).build();
            owner.getApplication().registerActivityLifecycleCallbacks(lifecycle);
            observing = true;
            manager.registerAudioDeviceCallback(devices, null);
            monitoring = true;
            input.startRecording();
            if (input.getRecordingState() != AudioRecord.RECORDSTATE_RECORDING) return false;
            output.play();
            active = true;
            return true;
        } catch (RuntimeException unavailable) {
            return false;
        } finally {
            if (!active) close();
        }
    }

    public synchronized boolean echoEnabled() { return echo != null && echo.getEnabled(); }

    // Return the transferred sample count, zero for backpressure or a negative
    // device error. Retry only the unconsumed suffix.
    public synchronized int read(short[] samples, int offset, int count) {
        return active ? input.read(samples, offset, count, AudioRecord.READ_NON_BLOCKING)
                      : AudioRecord.ERROR_INVALID_OPERATION;
    }

    public synchronized int write(short[] samples, int offset, int count) {
        return active ? output.write(samples, offset, count, AudioTrack.WRITE_NON_BLOCKING)
                      : AudioTrack.ERROR_INVALID_OPERATION;
    }

    public List<AudioDeviceInfo> routes() {
        mainThread();
        if (!active || Build.VERSION.SDK_INT < 31) return Collections.emptyList();
        return manager.getAvailableCommunicationDevices();
    }

    public AudioDeviceInfo currentRoute() {
        mainThread();
        return active && Build.VERSION.SDK_INT >= 31 ? manager.getCommunicationDevice() : null;
    }

    public boolean selectRoute(int id) {
        mainThread();
        if (!active || Build.VERSION.SDK_INT < 31) return false;
        try {
            for (AudioDeviceInfo device : routes()) {
                if (device.getId() == id && manager.setCommunicationDevice(device)) {
                    selectedId = id;
                    selected = true;
                    return true;
                }
            }
        } catch (RuntimeException unavailable) {
            return false;
        }
        return false;
    }

    @Override public synchronized void close() {
        mainThread();
        active = false;
        if (observing) {
            owner.getApplication().unregisterActivityLifecycleCallbacks(lifecycle);
            observing = false;
        }
        if (monitoring) {
            manager.unregisterAudioDeviceCallback(devices);
            monitoring = false;
        }
        if (echo != null) { echo.release(); echo = null; }
        if (input != null) { input.release(); input = null; }
        if (output != null) { output.release(); output = null; }
        if (selected && Build.VERSION.SDK_INT >= 31) {
            manager.clearCommunicationDevice();
            selected = false;
        }
        if (changedMode) {
            manager.setMode(previousMode);
            changedMode = false;
        }
        if (focus != null) {
            manager.abandonAudioFocusRequest(focus);
            focus = null;
        }
    }
}
