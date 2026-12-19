# Desktop and Android release checks

Run the application checks on the hardware you intend to ship. A passing loop
only covers the scenarios, device and duration recorded in its log. The resource
limits below are starting budgets for regression detection. Keep the complete
sample series for trend analysis.

## Windows Vulkan

Build the gCanvas SDK from this checkout's companion gCanvas source with
`slate install --preset sdk --components dev,runtime --prefix <sdk-directory>`.
Use the standard shader SDK and desktop dependency setup in that repository.
Point `GCANVAS_SDK_ROOT` at the installed SDK in the gUIkits shell. The opt-in
loop needs a gCanvas build that defines `GCANVAS_VULKAN_DEVICE_LEASE`.
A previously installed SDK without this feature still supports the ordinary host
tests. Rebuild the SDK and desktop host together to enable the loop.

For an app that repeatedly closes its last window and opens another, keep the
device in the object that owns the window loop. For example, after the first
successful `GCanvasWindowHost::create` call, acquire the lease before releasing
the host.

```cpp
auto device = first.host->retain_vulkan_device();
first.host.reset();
// Create, run and destroy subsequent hosts on the same owner thread.
device.reset();
```

Keep the last copy on the rendering thread. The device, allocator and driver
pools remain live until the last context and lease are released. Window,
swapchain, renderer and UI lifetimes stay local to each host. A single-window
app can keep its usual lifetime. The lease cannot hold an externally supplied
device and does not implement lost-device recovery.

From the gUIkits root, run the following in a fresh PowerShell session.

```powershell
$env:GUIKITS_SOAK_CYCLES = "1000"
slate test --preset release --filter test_gcanvas_window_host
```

The test performs 30 warm-up cycles to populate driver pools. It creates a
hidden Vulkan window, invalidates and presents three frames, checks shutdown,
and destroys the host each cycle. It alternates logical and pixel sizing.
Every ten cycles and at the end, it compares private memory, handles, threads,
USER and GDI resources with the post-warm-up baseline. Growth above 64 MiB,
16 handles, four threads, four USER objects or four GDI objects fails the test.
Omit the environment variable for normal regression tests.

## Android lifecycle

Use the [Pocket Notes build prerequisites](../examples/android_notes/README.md).
Connect an unlocked arm64 test device and keep it awake in the foreground.
Put SDK Platform Tools and Build Tools on PATH or pass `--adb` and `--aapt`.
From the repository root on Windows, run

```powershell
gUIkits/examples/android/gradlew.bat -p gUIkits/examples/android :pocket-notes:assembleSoak
python gUIkits/examples/android_notes/run_lifecycle.py --serial DEVICE_SERIAL --cycles 100
```

The runner checks the APK identity, refuses a pre-existing test package,
installs `org.flexui.pocketnotes.soak`, runs Android instrumentation and removes
that package on exit. A custom output directory requires `--apk PATH`. The
instrumentation and cover Activity are confined to the soak variant.
The device shows the test Activity while the test runs.

Each cycle edits a 40-section synthetic Markdown draft, destroys and recreates
the Surface, recreates the Activity, checks the restored source, and samples
preview pixels with PixelCopy. Every fifth cycle an opaque Activity covers the
screen, waits for a real stop and Surface teardown, then returns. The pixel
check detects blank previews with the default light theme. It does not compare
glyphs or guarantee the latest edit is visible.

After five warm-up cycles, the test samples native allocations, proportional
set size (PSS), file descriptors and threads every ten cycles and at the end.
Growth above 32 MiB native, 96 MiB PSS, 32 descriptors or eight threads fails
the run. The Python runner requires both a successful instrumentation code and
the requested completion count.

## Android release artifacts

From the repository root, use the same native SDK exports as the debug build.

```powershell
gUIkits/examples/android/gradlew.bat -p gUIkits/examples/android :pocket-notes:publishReleaseBundle :telemoji:publishReleaseBundle
```

The default outputs are `build/android-notes/pocket-notes-release.aab` and
`build/android-telemoji/telemoji-release.aab`. Override version fields with
`-Pguikits.versionCode=42 -Pguikits.versionName=1.0.0` or app-specific properties
such as `-Ppocket-notes.versionCode=42`. The task checks the JNI entry library,
gUIkits and the C++ runtime, and requires nonempty native symbol metadata for
every packaged arm64 library. The source libraries determine how much line
information is available. Archive each bundle with its build log and native
libraries.

These local bundles are unsigned by default. Use the application's release
signing pipeline and verify an installed build from the signed bundle before
distribution. The sample package IDs are `org.flexui.pocketnotes` and
`org.flexui.telemoji`. Check the intended app identity and upgrade path before
shipping.

## Remaining device checks

- Run 8–24 hours of representative workloads. Retain memory, frame interval,
  thermal and crash logs and compare with a matched baseline.
- Test Windows multi-monitor DPI changes, sleep and resume, driver recovery,
  text composition, and keyboard and screen-reader workflows.
- Test Android cold process recovery, saved data after upgrade, permission
  denial, reminders, lock and unlock, low memory, IME composition and TalkBack.
  Include the oldest supported OS and additional GPU vendors.
- Verify release signing, symbolication of a test crash, packaging, upgrade
  and rollback for each actual product.
