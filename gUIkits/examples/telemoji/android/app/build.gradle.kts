import org.gradle.api.file.DirectoryProperty
import org.gradle.api.file.RegularFileProperty
import org.gradle.api.provider.Property
import org.gradle.api.tasks.Input
import org.gradle.api.tasks.InputFile
import org.gradle.api.tasks.Internal
import org.gradle.api.tasks.OutputDirectory
import org.gradle.api.tasks.TaskAction
import org.gradle.process.ExecOperations
import javax.inject.Inject

plugins {
    id("com.android.application")
}

val embeddedCamera = providers.gradleProperty("telemoji.embeddedCamera").orNull?.toBooleanStrict() ?: false

android {
    buildFeatures.buildConfig = true
    if (embeddedCamera) {
        defaultConfig.testInstrumentationRunner = "org.guikits.preview.AttachmentCameraTest"
        sourceSets.getByName("androidTest").java.srcDir("src/cameraTest/java")
    }
    buildTypes.create("soak") {
        initWith(buildTypes.getByName("debug"))
        matchingFallbacks += "debug"
        applicationIdSuffix = ".soak"
    }
    namespace = "org.guikits.telemoji"
    defaultConfig {
        applicationId = if (embeddedCamera) "org.flexui.telemoji.camera" else "org.flexui.telemoji"
        manifestPlaceholders["telemojiLabel"] = if (embeddedCamera) "Telemoji Camera" else "Telemoji"
        buildConfigField("boolean", "EMBEDDED_CAMERA", embeddedCamera.toString())
    }
}

dependencies {
    implementation(project(":guikits-attachments"))
    if (embeddedCamera) implementation(project(":guikits-camera-screen"))
    "soakImplementation"("androidx.core:core:1.15.0")
}

abstract class PrepareTelemojiAssets : DefaultTask() {
    @get:Inject abstract val exec: ExecOperations
    @get:Input abstract val python: Property<String>
    @get:InputFile abstract val script: RegularFileProperty
    @get:InputFile abstract val fontScript: RegularFileProperty
    @get:InputFile abstract val demoData: RegularFileProperty
    @get:Internal abstract val fontCache: DirectoryProperty
    @get:OutputDirectory abstract val output: DirectoryProperty

    @TaskAction
    fun prepare() {
        exec.exec {
            commandLine(python.get(), "-B", script.get().asFile.path,
                "--cache", fontCache.get().asFile.path, "--output", output.get().asFile.path)
        }
    }
}

val prepareTelemojiAssets = tasks.register<PrepareTelemojiAssets>("prepareTelemojiAssets") {
    val hostPython = if (System.getProperty("os.name").startsWith("Windows")) "python" else "python3"
    python.set(providers.gradleProperty("telemoji.python").getOrElse(hostPython))
    script.set(layout.projectDirectory.file("../prepare_assets.py"))
    fontScript.set(layout.projectDirectory.file("../../prepare_emoji_font.py"))
    demoData.set(layout.projectDirectory.file("../../demo-data.json"))
    fontCache.set(layout.buildDirectory.dir("../../emoji-font"))
    output.set(layout.buildDirectory.dir("generated/telemoji/assets"))
}

androidComponents {
    onVariants { variant ->
        variant.sources.assets?.addGeneratedSourceDirectory(prepareTelemojiAssets, PrepareTelemojiAssets::output)
    }
}
