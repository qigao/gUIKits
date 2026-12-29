import com.android.build.api.artifact.SingleArtifact
import com.android.build.api.dsl.ApplicationExtension
import com.android.build.api.variant.ApplicationAndroidComponentsExtension
import org.gradle.api.file.DirectoryProperty
import org.gradle.api.file.FileSystemOperations
import org.gradle.api.file.RegularFileProperty
import org.gradle.api.provider.Property
import org.gradle.api.tasks.Input
import org.gradle.api.tasks.InputDirectory
import org.gradle.api.tasks.InputFile
import org.gradle.api.tasks.Internal
import org.gradle.api.tasks.Optional
import org.gradle.api.tasks.OutputDirectory
import org.gradle.api.tasks.OutputFile
import org.gradle.api.tasks.TaskAction
import org.gradle.api.tasks.UntrackedTask
import org.gradle.process.ExecOperations
import java.nio.file.Files
import java.nio.file.StandardCopyOption.REPLACE_EXISTING
import java.util.zip.ZipFile
import javax.inject.Inject

plugins {
    id("com.android.application") version "9.3.3" apply false
    id("com.android.library") version "9.3.3" apply false
}

@UntrackedTask(because = "Slate and Ninja track the native sources, toolchain, and SDK dependencies")
abstract class StageSlateJni : DefaultTask() {
    @get:Inject abstract val exec: ExecOperations
    @get:Inject abstract val files: FileSystemOperations
    @get:Input abstract val features: Property<String>
    @get:Input abstract val slateTarget: Property<String>
    @get:Input abstract val abi: Property<String>
    @get:Internal abstract val repo: DirectoryProperty
    @get:Internal abstract val nativeBuild: DirectoryProperty
    @get:Internal abstract val ndk: DirectoryProperty
    @get:Optional @get:Input abstract val sdkBundle: Property<String>
    @get:Optional @get:Input abstract val vcpkgRoot: Property<String>
    @get:Input abstract val externalStl: Property<Boolean>

    init { externalStl.convention(false) }

    @get:Optional @get:InputDirectory abstract val sharedJni: DirectoryProperty
    @get:Optional @get:Input abstract val nativeStage: Property<String>
    @get:OutputDirectory abstract val output: DirectoryProperty

    @TaskAction
    fun stage() {
        val prebuilt = nativeStage.orNull
        if (prebuilt != null) {
            stageLibraries(File(prebuilt))
            return
        }

        val environment = mutableMapOf<String, String>()
        sdkBundle.orNull?.let { path ->
            mapOf("salts-base" to "SALTS_BASE_ROOT", "cmeta" to "CMETA_ROOT",
                "salts-utils" to "SALTS_UTILS_ROOT", "toad" to "TOAD_ROOT",
                "gcanvas" to "GCANVAS_SDK_ROOT").forEach { (directory, key) ->
                val base = File(path, directory)
                val resolved = if (directory == "toad" && File(base, "android-arm64-v8a").isDirectory) {
                    File(base, "android-arm64-v8a")
                } else {
                    base
                }
                environment[key] = resolved.absolutePath
            }
        }
        vcpkgRoot.orNull?.let { environment["GUIKITS_ANDROID_VCPKG_ROOT"] = it }
        if (System.getenv("ANDROID_NDK_TOOLCHAIN_DIR").isNullOrBlank()) {
            val prebuiltNdk = ndk.get().asFile.resolve("toolchains/llvm/prebuilt")
            val host = prebuiltNdk.listFiles()?.singleOrNull { it.resolve("sysroot").isDirectory }
                ?: error("Cannot find the NDK LLVM host tools under $prebuiltNdk")
            environment["ANDROID_NDK_TOOLCHAIN_DIR"] = host.absolutePath
        }

        val scratch = temporaryDir.canonicalFile
        val runtime = Files.createTempDirectory(scratch.toPath(), "runtime-").toFile()
        try {
            exec.exec {
                workingDir(repo.get().asFile)
                environment(environment)
                val command = mutableListOf("slate")
                if (features.get().isNotEmpty()) {
                    command.addAll(listOf("exec", "with-options", "--", "install", "--features", features.get()))
                } else {
                    command.add("install")
                }
                commandLine(command + listOf("--preset", "android-ndk-arm64", "--target", slateTarget.get(),
                    "--build-dir", nativeBuild.get().asFile.path, "--prefix", runtime.path,
                    "--components", "runtime"))
            }
            stageLibraries(runtime)
        } finally {
            check(runtime.canonicalFile.parentFile == scratch)
            files.delete { delete(runtime) }
        }
    }

    private fun stageLibraries(runtime: File) {
        val libraries = runtime.walkTopDown().filter { it.isFile && it.extension == "so" }.groupBy { it.name }
        val duplicates = libraries.filterValues { it.size > 1 }.keys
        check(duplicates.isEmpty()) { "Duplicate JNI libraries in $runtime: $duplicates" }
        val missing = setOf("lib${slateTarget.get()}.so", "libc++_shared.so") - libraries.keys
        check(missing.isEmpty()) { "Missing JNI libraries in $runtime: $missing" }

        // An embedded screen may share the STL and Salts with its host.
        // Reject incompatible runtimes instead of choosing one by name.
        val shared = sharedJni.orNull?.asFile?.resolve(abi.get())
        val bundled = libraries.filter { (name, paths) ->
            // For a combined build use the camera stage's configured NDK
            // runtime once, in place of the STL bundled with the UI SDK.
            if (externalStl.get() && name == "libc++_shared.so") return@filter false
            val existing = shared?.resolve(name)
            if (existing == null || !existing.isFile) true else {
                check(Files.mismatch(paths.single().toPath(), existing.toPath()) == -1L) {
                    "Incompatible shared runtime $name in $runtime and $shared"
                }
                false
            }
        }
        val destination = output.get().asFile.resolve(abi.get())
        Files.createDirectories(destination.toPath())
        bundled.forEach { (name, paths) ->
            val source = paths.single().toPath()
            val target = destination.resolve(name).toPath()
            if (!Files.isRegularFile(target) || Files.mismatch(source, target) != -1L) {
                Files.copy(source, target, REPLACE_EXISTING)
            }
        }
        destination.listFiles()?.filter { it.isFile && it.extension == "so" && it.name !in bundled }
            ?.forEach { Files.delete(it.toPath()) }
    }
}

abstract class PublishReleaseBundle : DefaultTask() {
    @get:Input abstract val slateTarget: Property<String>
    @get:InputFile abstract val bundle: RegularFileProperty
    @get:OutputFile abstract val publishedBundle: RegularFileProperty

    @TaskAction
    fun publish() {
        val source = bundle.get().asFile
        ZipFile(source).use { zip ->
            val abi = "arm64-v8a"
            val prefix = "base/lib/$abi/"
            val libs = zip.entries().asSequence()
                .filter { it.name.startsWith(prefix) && it.name.endsWith(".so") && it.size > 0 }
                .map { it.name.removePrefix(prefix) }.toSet()
            val required = mutableSetOf("lib${slateTarget.get()}.so", "libc++_shared.so")
            if (slateTarget.get() == "guikits_android_camera_preview") required.add("libsalts.so")
            check(libs.none { it == "libgUIkits.so" || it == "libgUIkits_toad.so" }) {
                "Package the static gUIkits core and adapter in the JNI library"
            }
            check(libs.containsAll(required)) { "Missing release libraries: ${required - libs}" }
            val symbols = "BUNDLE-METADATA/com.android.tools.build.debugsymbols/$abi"
            for (lib in libs) {
                check((zip.getEntry("$symbols/$lib.dbg")?.size ?: 0L) > 0L) {
                    "Missing native debug metadata for $lib in $source"
                }
            }
            logger.lifecycle("Checked ${libs.size} $abi libraries and symbol files")
        }
        val output = publishedBundle.get().asFile.toPath()
        Files.createDirectories(output.parent)
        Files.copy(source.toPath(), output, REPLACE_EXISTING)
        logger.lifecycle("Release bundle written to $output")
    }
}

abstract class PublishAndroidApk : DefaultTask() {
    @get:InputDirectory abstract val packagedApks: DirectoryProperty
    @get:OutputFile abstract val publishedApk: RegularFileProperty

    @TaskAction
    fun publish() {
        val directory = packagedApks.get().asFile
        val source = directory.listFiles()?.singleOrNull { it.isFile && it.extension == "apk" }
            ?: error("Expected one APK in $directory")
        val output = publishedApk.get().asFile.toPath()
        Files.createDirectories(output.parent)
        Files.copy(source.toPath(), output, REPLACE_EXISTING)
        logger.lifecycle("APK written to $output")
    }
}

data class SlateAndroidApp(val target: String, val output: String, val apk: String, val features: String = "")

val apps = mapOf(
    "mobile-patterns" to SlateAndroidApp("guikits_android_patterns", "android-patterns", "mobile-patterns-debug.apk"),
    "camera-preview" to SlateAndroidApp("guikits_android_camera_preview", "camera-preview", "camera-preview-debug.apk", "turbo-camera"),
    "telemoji" to SlateAndroidApp("guikits_android_telemoji", "android-telemoji", "telemoji-debug.apk"),
    "pocket-notes" to SlateAndroidApp("guikits_android_notes", "android-notes", "pocket-notes-debug.apk"),
)
val repository = layout.projectDirectory.dir("../../..")

subprojects {
    val app = apps[name] ?: return@subprojects
    fun appProperty(key: String) = providers.gradleProperty("$name.$key")
        .orElse(providers.gradleProperty("guikits.$key"))
    fun repoPath(key: String) = appProperty(key).map { repository.asFile.resolve(it).absolutePath }
    val voiceSdk = providers.environmentVariable("GUIKITS_TURBOMEDIA_ROOT").orNull
        ?.takeIf { name == "telemoji" && it.isNotBlank() }
        ?.let { file(it) }
        ?.takeIf { sdk ->
            val marker = sdk.resolve("components.txt")
            if (!marker.exists()) true // Existing audio-only SDK.
            else {
                val parts = marker.readText().trim().split(" ")
                require(parts.first() == "android") { "Expected an Android media SDK" }
                "audio" in parts
            }
        }
    val embedCamera = name == "telemoji" &&
        providers.gradleProperty("telemoji.embeddedCamera").orNull?.toBooleanStrict() == true
    val outputName = if (embedCamera) "android-telemoji-camera" else app.output
    val artifacts = repoPath("output").orNull?.let(::file) ?: repository.dir("build/$outputName").asFile
    layout.buildDirectory.set(artifacts.resolve("gradle/app"))

    plugins.withId("com.android.application") {
        extensions.configure<ApplicationExtension> {
            if (app != apps.getValue("camera-preview")) {
                sourceSets.getByName("main").java.srcDir(repository.dir("gUIkits/modules/mobile/android/java"))
            }
            val mediaSdk = voiceSdk ?: providers.environmentVariable("GUIKITS_TURBOMEDIA_ROOT")
                .orNull?.takeIf { embedCamera && it.isNotBlank() }?.let(::file)
            mediaSdk?.let { sourceSets.getByName("main").assets.srcDir(it.resolve("licenses")) }
            voiceSdk?.let {
                listOf("debug", "release").forEach { buildType ->
                    sourceSets.getByName(buildType).manifest.srcFile("src/voice/AndroidManifest.xml")
                }
            }
            compileSdk = appProperty("compileSdk").map(String::toInt).getOrElse(36)
            appProperty("buildTools").orNull?.let { buildToolsVersion = it }
            ndkVersion = appProperty("ndkVersion").getOrElse("28.2.13676358")
            defaultConfig {
                minSdk = 26
                targetSdk = 35
                versionCode = appProperty("versionCode").map(String::toInt).getOrElse(1)
                versionName = appProperty("versionName").getOrElse("0.1")
                ndk { abiFilters.add("arm64-v8a") }
            }
            compileOptions {
                sourceCompatibility = JavaVersion.VERSION_17
                targetCompatibility = JavaVersion.VERSION_17
            }
            buildTypes.getByName("release") {
                ndk.debugSymbolLevel = "FULL"
            }
            val existingDebugKey = artifacts.resolve("debug.keystore")
            if (existingDebugKey.isFile) {
                signingConfigs.getByName("debug").storeFile = existingDebugKey
            }
        }

        extensions.configure<ApplicationAndroidComponentsExtension> {
            val androidNdk = sdkComponents.ndkDirectory
            onVariants { variant ->
                val label = variant.name.replaceFirstChar { it.uppercaseChar() }
                val stage = tasks.register<StageSlateJni>("stage${label}SlateJni") {
                    features.set(if (voiceSdk != null) "turbo-audio" else app.features)
                    slateTarget.set(app.target)
                    externalStl.set(embedCamera)
                    abi.set("arm64-v8a")
                    repo.set(repository)
                    nativeBuild.set(artifacts.resolve("slate/${variant.name}/arm64-v8a"))
                    ndk.set(androidNdk)
                    sdkBundle.set(repoPath("sdkBundle"))
                    vcpkgRoot.set(repoPath("vcpkgRoot"))
                    nativeStage.set(repoPath("nativeStage"))
                    output.set(layout.buildDirectory.dir("generated/slate/jniLibs/${variant.name}"))
                }
                variant.sources.jniLibs?.addGeneratedSourceDirectory(stage, StageSlateJni::output)
                if (embedCamera) {
                    val camera = apps.getValue("camera-preview")
                    val cameraStage = tasks.register<StageSlateJni>("stage${label}CameraJni") {
                        features.set(camera.features)
                        slateTarget.set(camera.target)
                        abi.set("arm64-v8a")
                        repo.set(repository)
                        nativeBuild.set(artifacts.resolve("slate-camera/${variant.name}/arm64-v8a"))
                        ndk.set(androidNdk)
                        sdkBundle.set(repoPath("sdkBundle"))
                        vcpkgRoot.set(repoPath("vcpkgRoot"))
                        nativeStage.set(repoPath("cameraNativeStage"))
                        sharedJni.set(stage.flatMap { it.output })
                        output.set(layout.buildDirectory.dir("generated/camera/jniLibs/${variant.name}"))
                    }
                    variant.sources.jniLibs?.addGeneratedSourceDirectory(cameraStage, StageSlateJni::output)
                }
                if (variant.name == "release") {
                    tasks.register<PublishReleaseBundle>("publishReleaseBundle") {
                        slateTarget.set(app.target)
                        bundle.set(variant.artifacts.get(SingleArtifact.BUNDLE))
                        publishedBundle.set(artifacts.resolve(app.apk.removeSuffix("-debug.apk") + "-release.aab"))
                    }
                }
                if (variant.name == "debug") {
                    tasks.register<PublishAndroidApk>("publishDebugApk") {
                        packagedApks.set(variant.artifacts.get(SingleArtifact.APK))
                        publishedApk.set(artifacts.resolve(app.apk))
                    }
                }
            }
        }
    }
}
