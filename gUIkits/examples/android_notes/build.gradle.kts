plugins {
    id("com.android.application")
}

android {
    // Both Noto subsets and their OFL notice are shared with the iOS bundle.
    sourceSets.getByName("main").assets.srcDir("../fonts")
    buildTypes.create("soak") {
        initWith(buildTypes.getByName("debug"))
        applicationIdSuffix = ".soak"
    }
    namespace = "org.guikits.pocketnotes"
    defaultConfig { applicationId = "org.flexui.pocketnotes" }
}
