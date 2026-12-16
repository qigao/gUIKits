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

android {
    namespace = "org.guikits.telemoji"
    defaultConfig { applicationId = "org.flexui.telemoji" }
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
