# Slate build options

Run commands from the repository root with Slate 0.1.28. Select the OS and
compiler once, then use the same preset for building, testing and installing.
Omit `--preset` to use `native` on the build host.

| Preset | Platform | Toolchain |
| --- | --- | --- |
| `windows-llvm-mingw` | Windows x64 | LLVM-MinGW |
| `linux-clang` | Linux x64 | Clang |
| `macos-clang` | macOS arm64 | Clang |
| `android-ndk-arm64` | Android arm64 | NDK Clang |
| `ios-clang-arm64` | iPhoneOS arm64 | Apple Clang |

Use `--target` for one program, `--targets` for several and `--label` for a test suite.
SDK restore profiles and `slate exec` application commands keep their original names.

```sh
slate build --preset windows-llvm-mingw --target gUIkits
slate test --preset linux-clang --label xml-runtime
slate build --preset android-ndk-arm64 --target guikits_android_notes
slate exec with-options -- test --preset linux-clang --sanitize address,undefined --label xml-runtime
slate exec with-options -- build --preset ios-clang-arm64 --features metal,turbo-audio --target guikits_ios_telemoji
```

## Migrating existing commands

| Previous selection | Current selection |
| --- | --- |
| `release`, `desktop-sdk` | `native` or the explicit desktop preset |
| `release-mingw` | `windows-llvm-mingw` |
| `android-arm64`, `android-notes`, `telemoji-android` | `android-ndk-arm64` and the app target |
| `ios-arm64` | `ios-clang-arm64` |
| `release-lucid-embed` | Desktop preset with `--features lucid-embed` |
| `linux-asan` | `linux-clang` with `--sanitize address,undefined` |
| Windows, Android or iOS device builds | Corresponding platform with `--features media-devices` |
| Meeting or Relay | Android with `--features meeting-android` or `--features relay-android` |
| Notes or Telemoji on iOS | iOS with `--features moltenvk` or `--features metal` |
| Telemoji voice | Add `turbo-audio` to the Android or iOS feature list |
| Mobile playback, audio, video, surface or camera | `turbo-playback`, `turbo-audio`, `turbo-video`, `video-surface` or `turbo-camera` |
| Android RTC | `--features turbo-rtc` |
| Combined Android media | `--features turbo-audio,turbo-video,turbo-rtc,turbo-camera` |

For commands with features or sanitizers, use `slate exec with-options --`
before the Slate action. The helper requires Python 3. Audio enables playback.
Camera enables surfaces and surfaces enable frames. Supply the matching SDKs
as described in the [mobile porting guide](../../gUIkits/docs/MOBILE_PORTING.md).
The Gradle and iOS app builders select these options automatically.

Slate 0.1.28 reads these options from its project manifest. The helper writes
a separate manifest under `out/slate-options/` and links source directories
into it. Build outputs default to a separate directory per option set.
Pass `--build-dir` to choose an explicit output location. The source
manifest and local `.env` stay unchanged.

For the standalone Linux highlighter check, run
`slate test --root gUIkits/tests/text/highlighter --target test_highlighter_factory_tsan`.
