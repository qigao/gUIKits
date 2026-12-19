package org.guikits.pocketnotes;

// Used by both the Activity and cold JobService launches.
final class NotesRuntime {
    static { System.loadLibrary("guikits_android_notes"); }

    private NotesRuntime() {}

    static native boolean nativeWrite(Runnable job);
}
