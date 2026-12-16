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
include(":telemoji", ":pocket-notes")
project(":telemoji").projectDir = file("../telemoji/android/app")
project(":pocket-notes").projectDir = file("../android_notes")
