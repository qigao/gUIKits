plugins { id("com.android.library") }

extensions.configure<com.android.build.api.dsl.LibraryExtension> {
    namespace = "org.guikits.mobile.camera"
    compileSdk = 36
    defaultConfig { minSdk = 26 }
    sourceSets.getByName("main").java.srcDir("../android")
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
