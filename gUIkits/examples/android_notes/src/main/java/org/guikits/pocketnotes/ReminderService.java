package org.guikits.pocketnotes;

import android.app.job.JobParameters;
import android.content.Context;
import android.content.Intent;
import org.guikits.mobile.LocalReminder;

// Cold starts need neither the editor nor the note text.
public final class ReminderService extends LocalReminder {
    private static final String CHANNEL = "reminders";
    private static final String LABEL = "Note reminders";

    static String schedule(Context context) {
        switch (schedule(context, ReminderService.class, 1, CHANNEL, LABEL, 3600000, true)) {
            case SCHEDULED: return "Reminder set for ~1h";
            case DISABLED: return "Notifications off";
            default: return "Reminder failed";
        }
    }

    @Override protected boolean submit(Runnable work) { return NotesRuntime.nativeWrite(work); }

    @Override protected void execute(JobParameters job) {
        Intent open = new Intent(this, NotesActivity.class)
                .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        notifyIfCurrent(job, CHANNEL, LABEL, "Pocket Notes", "Review your note",
                android.R.drawable.ic_menu_edit, open);
    }
}
