package org.guikits.mobile;

import java.nio.ByteBuffer;

// One producer, one render owner. Only the newest waiting frame survives.
// Neither owner holds this monitor while copying camera data or rendering.
public final class LatestVideoFrame {
    private final ByteBuffer[] slots = new ByteBuffer[3];
    private final long[] timestamps = new long[3];
    private int writing, reading = 1, middle = 2;
    private boolean pending;

    public LatestVideoFrame(int bytes) {
        if (bytes <= 0 || bytes > 4096 * 2160 * 3) throw new IllegalArgumentException("Frame size");
        for (int i = 0; i < slots.length; ++i) slots[i] = ByteBuffer.allocateDirect(bytes);
    }

    public ByteBuffer writable() { return slots[writing]; }

    // True means the caller must schedule a render task.
    public synchronized boolean publish(long timestampUs) {
        timestamps[writing] = timestampUs;
        int previous = middle;
        middle = writing;
        writing = previous;
        boolean schedule = !pending;
        pending = true;
        return schedule;
    }

    // Consumer only, after take(). Source clock, not wall time.
    public long timestampUs() { return timestamps[reading]; }

    // Borrow until this consumer calls take again.
    public synchronized ByteBuffer take() {
        if (!pending) return null;
        int previous = reading;
        reading = middle;
        middle = previous;
        pending = false;
        return slots[reading];
    }
}
