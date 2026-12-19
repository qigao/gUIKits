import java.nio.ByteBuffer;
import org.guikits.mobile.LatestVideoFrame;

// Host JDK test. No Android runtime or camera required.
public final class LatestVideoFrameTest {
    private static void check(boolean ok) {
        if (!ok) throw new AssertionError();
    }

    public static void main(String[] args) throws InterruptedException {
        LatestVideoFrame frames = new LatestVideoFrame(64);
        check(frames.take() == null);
        frames.writable().putInt(0, 1);
        check(frames.publish(1));
        frames.writable().putInt(0, 2);
        check(!frames.publish(2));
        ByteBuffer held = frames.take();
        check(held.getInt(0) == 2 && frames.timestampUs() == 2);
        final int count = 100000;
        Thread producer = new Thread(() -> {
            for (int n = 3; n <= count; n++) {
                ByteBuffer buffer = frames.writable();
                for (int i = 0; i < 64; i += 4) buffer.putInt(i, n);
                frames.publish(n);
            }
        });
        producer.start();
        long last = 2;
        long deadline = System.nanoTime() + 10_000_000_000L;
        while (last != count) {
            check(System.nanoTime() < deadline);
            ByteBuffer frame = frames.take();
            if (frame == null) { Thread.yield(); continue; }
            long now = frames.timestampUs();
            check(now > last);
            for (int i = 0; i < 64; i += 4) check(frame.getInt(i) == now);
            last = now;
        }
        producer.join();
        check(frames.take() == null);
        System.out.println("PASS 100000 frames, coalesced wakeups, timestamps and slot ownership");
    }
}
