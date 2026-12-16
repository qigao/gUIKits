import com.android.build.api.artifact.SingleArtifact
import com.android.build.api.dsl.ApplicationExtension
import com.android.build.api.variant.ApplicationAndroidComponentsExtension
import org.gradle.api.file.DirectoryProperty
import org.gradle.api.file.FileSystemOperations
import org.gradle.api.file.RegularFileProperty
import org.gradle.api.provider.Property
import org.gradle.api.tasks.Input
import org.gradle.api.tasks.InputDirectory
import org.gradle.api.tasks.Internal
import org.gradle.api.tasks.Optional
import org.gradle.api.tasks.OutputDirectory
import org.gradle.api.tasks.OutputFile
import org.gradle.api.tasks.TaskAction
import org.gradle.api.tasks.UntrackedTask
import org.gradle.process.ExecOperations
import java.nio.file.Files
import java.nio.file.StandardCopyOption.REPLACE_EXISTING
import javax.inject.Inject

plugins {
    id("com.android.application") version "9.3.3" apply false
}

@UntrackedTask(because = "Slate and Ninja track the native sources, toolchain, and SDK dependencies")
abstract class StageSlateJni : DefaultTask() {
    @get:Inject abstract val exec: ExecOperations
    @get:Inject abstract val files: FileSystemOperations
    @get:Input abstract val preset: Property<String>
    @get:Input abstract val slateTarget: Property<String>
    @get:Input abstract val abi: Property<String>
    @get:Internal abstract val repo: DirectoryProperty
    @get:Internal abstract val nativeBuild: DirectoryProperty
    @get:Internal abstract val ndk: DirectoryProperty
    @get:Optional @get:Input abstract val sdkBundle: Property<String>
    @get:Optional @get:Input abstract val vcpkgRoot: Property<String>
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
                commandLine("slate", "install", "--preset", preset.get(), "--target", slateTarget.get(),
                    "--build-dir", nativeBuild.get().asFile.path, "--prefix", runtime.path,
                    "--components", "runtime")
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

        val destination = output.get().asFile.resolve(abi.get())
        Files.createDirectories(destination.toPath())
        libraries.forEach { (name, paths) ->
            val source = paths.single().toPath()
            val target = destination.resolve(name).toPath()
            if (!Files.isRegularFile(target) || Files.mismatch(source, target) != -1L) {
                Files.copy(source, target, REPLACE_EXISTING)
            }
        }
        destination.listFiles()?.filter { it.isFile && it.extension == "so" && it.name !in libraries }
            ?.forEach { Files.delete(it.toPath()) }
    }
}

abstract class PublishAndroidApk : DefaultTask() {
    @get:InputDirectory abstract val packagedApks: DirectoryProperty
    @get:OutputFile abstract val publishedApk: RegularFileProperty

    @TaskAction
    fun publish() {
        val directory = packagedApks.get().asFile
        val source = directory.listFiles()?.singleOrNull { it.isFile && it.extension == "apk" }
            ?: error("Expected one debug APK in $directory")
        val output = publishedApk.get().asFile.toPath()
        Files.createDirectories(output.parent)
        Files.copy(source.toPath(), output, REPLACE_EXISTING)
        logger.lifecycle("APK written to $output")
    }
}

data class SlateAndroidApp(val preset: String, val target: String, val output: String, val apk: String)

val apps = mapOf(
    "telemoji" to SlateAndroidApp("telemoji-android", "guikits_android_telemoji", "android-telemoji", "telemoji-debug.apk"),
    "pocket-notes" to SlateAndroidApp("android-notes", "guikits_android_notes", "android-notes", "pocket-notes-debug.apk"),
)
val repository = layout.projectDirectory.dir("../../..")

subprojects {
    val app = apps.getValue(name)
    fun appProperty(key: String) = providers.gradleProperty("$name.$key")
        .orElse(providers.gradleProperty("guikits.$key"))
    fun repoPath(key: String) = appProperty(key).map { repository.asFile.resolve(it).absolutePath }
    val artifacts = repoPath("output").orNull?.let(::file) ?: repository.dir("build/${app.output}").asFile
    layout.buildDirectory.set(artifacts.resolve("gradle/app"))

    plugins.withId("com.android.application") {
        extensions.configure<ApplicationExtension> {
            compileSdk = appProperty("compileSdk").map(String::toInt).getOrElse(36)
            appProperty("buildTools").orNull?.let { buildToolsVersion = it }
            ndkVersion = appProperty("ndkVersion").getOrElse("28.2.13676358")
            defaultConfig {
                minSdk = 26
                targetSdk = 35
                versionCode = 1
                versionName = "0.1"
                ndk { abiFilters.add("arm64-v8a") }
            }
            compileOptions {
                sourceCompatibility = JavaVersion.VERSION_17
                targetCompatibility = JavaVersion.VERSION_17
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
                    preset.set(app.preset)
                    slateTarget.set(app.target)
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
