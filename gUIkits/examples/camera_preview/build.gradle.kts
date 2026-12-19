plugins { id("com.android.application") }

dependencies { implementation(project(":guikits-camera-screen")) }

android {
    namespace = "org.guikits.preview"
    defaultConfig {
        applicationId = "org.flexui.camera.preview"
        testInstrumentationRunner = "org.guikits.preview.RawEditorTest"
    }
    System.getenv("GUIKITS_TURBOMEDIA_ROOT")?.let {
        sourceSets.getByName("main").assets.srcDir(file("$it/licenses"))
    }
}
