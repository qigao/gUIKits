package org.guikits.mobile;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.graphics.drawable.Icon;
import android.media.AudioAttributes;
import android.media.AudioFocusRequest;
import android.media.AudioManager;
import android.media.MediaMetadata;
import android.media.MediaPlayer;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;

import java.io.IOException;

// Opt-in mediaPlayback service. Hosts must declare it non-exported and start
// it from a visible user action. No microphone or automatic restart.
public class MusicService extends Service {
    private static final String CHANNEL = "guikits.playback";
    private static final int ID = 0x4755;
    private static final String STOP = "org.guikits.mobile.STOP";
    protected static final String TOGGLE = "org.guikits.mobile.TOGGLE";
    private final Handler main = new Handler(Looper.getMainLooper());
    private final AudioAttributes media = new AudioAttributes.Builder()
            .setUsage(AudioAttributes.USAGE_MEDIA)
            .setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build();
    private MediaSession session;
    private MediaPlayer player;
    private AudioManager manager;
    private AudioFocusRequest focus;
    private boolean prepared, playing;
    private long generation;
    private String title;
    private final BroadcastReceiver unplugged = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction())) end();
        }
    };
    private final Runnable expire = this::end;

    public static void play(Context context, Uri source, String title) {
        context.startForegroundService(new Intent(context, MusicService.class)
                .setData(source).putExtra("title", title));
    }

    @Override public IBinder onBind(Intent intent) { return null; }

    @Override public void onCreate() {
        super.onCreate();
        manager = getSystemService(AudioManager.class);
        getSystemService(NotificationManager.class).createNotificationChannel(
                new NotificationChannel(CHANNEL, "Music", NotificationManager.IMPORTANCE_LOW));
        session = new MediaSession(this, CHANNEL);
        session.setCallback(new MediaSession.Callback() {
            @Override public void onPlay() { resume(); }
            @Override public void onPause() { pause(); }
            @Override public void onStop() { end(); }
        });
        IntentFilter filter = new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
        if (Build.VERSION.SDK_INT >= 33) registerReceiver(unplugged, filter, RECEIVER_NOT_EXPORTED);
        else registerReceiver(unplugged, filter);
    }

    @Override public int onStartCommand(Intent intent, int flags, int id) {
        if (intent == null || STOP.equals(intent.getAction())) {
            end();
        } else if (TOGGLE.equals(intent.getAction())) {
            if (playing) pause();
            else resume();
        } else {
            release();
            title = intent.getStringExtra("title");
            if (title == null || title.isEmpty()) title = getApplicationInfo().loadLabel(getPackageManager()).toString();
            try {
                session.setMetadata(new MediaMetadata.Builder()
                        .putString(MediaMetadata.METADATA_KEY_TITLE, title).build());
                session.setActive(true);
                publish(PlaybackState.STATE_BUFFERING);
                Uri source = intent.getData();
                if (source == null) throw new IllegalArgumentException("Missing media URI");
                player = new MediaPlayer();
                player.setAudioAttributes(media);
                player.setOnPreparedListener(p -> {
                    if (p == player) { prepared = true; resume(); }
                });
                player.setOnCompletionListener(p -> {
                    if (p == player) {
                        onPlaybackState(PlaybackState.STATE_STOPPED);
                        end();
                    }
                });
                player.setOnErrorListener((p, what, extra) -> {
                    if (p == player) end();
                    return true;
                });
                player.setDataSource(this, source);
                player.prepareAsync();
                main.postDelayed(expire, 30000);
            } catch (IOException | RuntimeException error) {
                end();
            }
        }
        return START_NOT_STICKY;
    }

    private PendingIntent command(String action) {
        return PendingIntent.getService(this, 0, new Intent(this, getClass()).setAction(action),
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
    }

    private void publish(int state) {
        long actions = PlaybackState.ACTION_STOP;
        if (prepared) actions |= playing ? PlaybackState.ACTION_PAUSE : PlaybackState.ACTION_PLAY;
        session.setPlaybackState(new PlaybackState.Builder().setActions(actions)
                .setState(state, prepared ? player.getCurrentPosition() : 0, playing ? 1f : 0f).build());
        Notification.Builder note = new Notification.Builder(this, CHANNEL)
                .setSmallIcon(android.R.drawable.ic_media_play).setContentTitle(title)
                .setCategory(Notification.CATEGORY_TRANSPORT).setOngoing(playing)
                .setStyle(new Notification.MediaStyle().setMediaSession(session.getSessionToken())
                        .setShowActionsInCompactView(0));
        if (prepared) note.addAction(new Notification.Action.Builder(
                Icon.createWithResource(this,
                        playing ? android.R.drawable.ic_media_pause : android.R.drawable.ic_media_play),
                playing ? "Pause" : "Play", command(TOGGLE)).build());
        note.addAction(new Notification.Action.Builder(
                Icon.createWithResource(this, android.R.drawable.ic_delete), "Stop",
                command(STOP)).build());
        startForeground(ID, note.build());
        onPlaybackState(state);
    }

    protected void onPlaybackState(int state) {}

    private void resume() {
        if (!prepared || playing) return;
        main.removeCallbacks(expire);
        try {
            long requestId = ++generation;
            AudioFocusRequest request = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                    .setAudioAttributes(media).setWillPauseWhenDucked(true)
                    .setOnAudioFocusChangeListener(change -> {
                        if (change < 0 && requestId == generation && playing) pause();
                    }).build();
            focus = request;
            if (manager.requestAudioFocus(request) != AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
                end();
                return;
            }
            player.start();
            playing = true;
            publish(PlaybackState.STATE_PLAYING);
        } catch (RuntimeException unavailable) {
            end();
        }
    }

    private void pause() {
        if (!playing) return;
        player.pause();
        playing = false;
        abandon();
        publish(PlaybackState.STATE_PAUSED);
        main.postDelayed(expire, 60000);
    }

    private void abandon() {
        if (focus != null) manager.abandonAudioFocusRequest(focus);
        focus = null;
    }

    private void release() {
        main.removeCallbacks(expire);
        playing = prepared = false;
        if (player != null) player.release();
        player = null;
        abandon();
        session.setActive(false);
    }

    private void end() {
        release();
        stopForeground(STOP_FOREGROUND_REMOVE);
        stopSelf();
    }

    @Override public void onDestroy() {
        release();
        session.release();
        unregisterReceiver(unplugged);
        super.onDestroy();
    }
}
