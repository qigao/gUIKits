package org.guikits.mobile;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.job.JobInfo;
import android.app.job.JobParameters;
import android.app.job.JobScheduler;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;

public abstract class LocalReminder extends BackgroundJob {
    public enum Result { SCHEDULED, DISABLED, FAILED }

    private static boolean enabled(Context context, String channel, String label) {
        NotificationManager manager = context.getSystemService(NotificationManager.class);
        manager.createNotificationChannel(new NotificationChannel(
                channel, label, NotificationManager.IMPORTANCE_DEFAULT));
        NotificationChannel registered = manager.getNotificationChannel(channel);
        return manager.areNotificationsEnabled() && registered != null &&
                registered.getImportance() != NotificationManager.IMPORTANCE_NONE;
    }

    public static Result schedule(Context context, Class<? extends LocalReminder> service, int id,
                                  String channel, String label, long delayMs, boolean persisted) {
        if (delayMs < 0 || delayMs > Long.MAX_VALUE - 300000) return Result.FAILED;
        try {
            if (!enabled(context, channel, label)) return Result.DISABLED;
            JobInfo request = new JobInfo.Builder(id, new ComponentName(context, service))
                    .setMinimumLatency(delayMs).setOverrideDeadline(delayMs + 300000)
                    .setPersisted(persisted).build();
            int result = context.getSystemService(JobScheduler.class).schedule(request);
            return result == JobScheduler.RESULT_SUCCESS ? Result.SCHEDULED : Result.FAILED;
        } catch (RuntimeException unavailable) {
            return Result.FAILED;
        }
    }

    protected final void notifyIfCurrent(JobParameters job, String channel, String label,
                                         String title, String body, int icon, Intent open) {
        if (!enabled(this, channel, label)) return;
        int flags = PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT;
        Notification notification = new Notification.Builder(this, channel)
                .setContentTitle(title).setContentText(body).setSmallIcon(icon)
                .setContentIntent(PendingIntent.getActivity(this, job.getJobId(), open, flags))
                .setVisibility(Notification.VISIBILITY_PRIVATE).setAutoCancel(true).build();
        if (current(job)) getSystemService(NotificationManager.class).notify(job.getJobId(), notification);
    }
}
