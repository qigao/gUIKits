plugins {
    id("com.android.application")
}

// Pocket UI only uses the frame clock and Back callbacks. Leave the optional
// notification, audio and background services out of this permission-free app.
val mobileJava = file("../../modules/mobile/android/java")
val pocketJava = layout.buildDirectory.dir("generated/pocketJava")
val collectPocketJava = tasks.register<Sync>("collectPocketJava") {
    from(mobileJava) { include("**/BackGesture.java", "**/DisplayFrames.java") }
    into(pocketJava)
}
tasks.named("preBuild") { dependsOn(collectPocketJava) }

android {
    namespace = "org.guikits.patterns"
    sourceSets.getByName("main").apply {
        assets.directories.add("../fonts")
        java.directories.removeIf { file(it) == mobileJava }
        java.directories.add(pocketJava.get().asFile.absolutePath)
    }
    androidResources.ignoreAssetsPattern = "studio-code-sc.otf"
    defaultConfig { applicationId = "org.guikits.patterns" }
}
