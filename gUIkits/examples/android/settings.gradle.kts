pluginManagement {
    repositories {
        google()
        mavenCentral()
        gradlePluginPortal()
    }
}

dependencyResolutionManagement {
    repositoriesMode.set(RepositoriesMode.FAIL_ON_PROJECT_REPOS)
    repositories {
        google()
        mavenCentral()
    }
}

rootProject.name = "gUIkits Android examples"
include(":camera-preview", ":telemoji", ":pocket-notes", ":guikits-attachments")
include(":guikits-camera-screen")
include(":mobile-patterns")
project(":mobile-patterns").projectDir = file("../mobile_patterns")
project(":guikits-camera-screen").projectDir = file("../../modules/mobile/video/android-screen")
project(":guikits-attachments").projectDir = file("../../modules/mobile/android/attachments")
project(":camera-preview").projectDir = file("../camera_preview")
project(":telemoji").projectDir = file("../telemoji/android/app")
project(":pocket-notes").projectDir = file("../android_notes")
