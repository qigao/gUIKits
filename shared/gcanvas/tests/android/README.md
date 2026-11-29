# Android GLES lifecycle qualification

This is a self-testing Android application for the gCanvas OpenGLES + AndroidEGL path.

The app intentionally keeps one native `gCanvas::Context`, a custom color-matrix Material,
and its uploaded textures alive
while Java removes the first `SurfaceView` and creates a replacement `SurfaceView`.

The native sequence is:

1. create `AndroidEglHost` and `gCanvas::OpenGLES`
2. upload a persistent green texture
3. execute the shared image-material pixel cases, then render/read back a red first frame
4. `surfaceDestroyed` -> `AndroidEglHost::suspend(context)`
5. create a replacement Android Surface
6. `AndroidEglHost::resume(context, new_window)`
7. verify the same custom Material and parameters after resume, then draw the previously
   uploaded texture, text and analytic primitives
8. read back a green center pixel and report PASS

No gCanvas Context, shader program, font atlas, or test texture is recreated between steps 4 and 7.

## Build and run

The lifecycle fixture has no AndroidX, third-party Java code, Gradle plugin
or Maven dependency. Build the actual JNI target with NDK 28.2.13676358 and
CMake 3.22.1, compile Java 8 bytecode with JDK 17 (`--release 8`) and the API 35
android.jar on the classpath, then use D8 with that Android platform library
to lower and desugar the Activity's lambdas, and create/sign a debuggable APK with SDK
build-tools 36.0.0. All native libraries are packaged from the actual build,
including the Salts shared target. No Gradle or alternate build path remains.

After restoring the SDK/native dependencies using the existing runtime
workflow, run from the repository root:

```sh
bash shared/gcanvas/tests/android/build-lifecycle-apk.sh
bash shared/gcanvas/tests/android/run-emulator-lifecycle.sh
```

The second command requires a booted x86_64 API 35 emulator. The local test
key is created only for this APK, not for production signing. No artifact or
installation-only probe counts as a runtime pass.

The workflow restores the published CMeta 0.1.7 and SaltsBase 0.1.8 Android x64 SDKs and
packages `libsalts.so` through the canonical imported target. The APK uses minimum API 26
and the existing API 35 emulator. Pinned nlohmann-json/PicoSHA2 header-only exports and
the SHA256-verified FreeType 2.14.3 source are restored through curl before native configure.
The runtime consumes the committed real Slang assets and contains no shader compiler.
The small local
`stb_image.h` shim intentionally disables file image loading because this qualification uses only
memory-backed image creation.
