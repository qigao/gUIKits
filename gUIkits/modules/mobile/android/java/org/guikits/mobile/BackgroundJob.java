package org.guikits.mobile;

import android.app.job.JobParameters;
import android.app.job.JobService;
import android.os.Handler;
import android.os.Looper;

// One outstanding job per service instance. The application provides its
// bounded executor. Stop invalidates any queued work and late completion.
public abstract class BackgroundJob extends JobService {
    private final Handler main = new Handler(Looper.getMainLooper());
    private volatile JobParameters running;

    protected abstract boolean submit(Runnable work);
    protected abstract void execute(JobParameters job);
    protected final boolean current(JobParameters job) { return running == job; }

    @Override public boolean onStartJob(JobParameters job) {
        if (running != null) {
            main.post(() -> jobFinished(job, true));
            return true;
        }
        running = job;
        boolean accepted = submit(() -> {
            boolean retry = false;
            try {
                if (running == job) execute(job);
            } catch (SecurityException denied) {
                // Retrying cannot restore revoked access.
            } catch (RuntimeException transientFailure) {
                retry = true;
            }
            boolean reschedule = retry;
            main.post(() -> finish(job, reschedule));
        });
        if (!accepted) main.post(() -> finish(job, true));
        return true;
    }

    private void finish(JobParameters job, boolean retry) {
        if (running != job) return;
        running = null;
        jobFinished(job, retry);
    }

    @Override public boolean onStopJob(JobParameters job) {
        // A stop callback can carry a different JobParameters instance.
        // Keep identity checks on worker completions to reject old generations.
        JobParameters active = running;
        if (active == null || active.getJobId() != job.getJobId()) return false;
        running = null;
        return true;
    }

}
