// SPDX-License-Identifier: MPL-2.0
plugins {
    id("com.android.application") version "8.9.2"
}

android {
    namespace = "io.github.homer1990.pastthebezel.trio"
    compileSdk = 35
    sourceSets.getByName("main").java.srcDir("../home-shared/src/main/java")

    defaultConfig {
        applicationId = "io.github.homer1990.pastthebezel.hinge"
        minSdk = 32
        targetSdk = 35
        versionCode = 9
        versionName = "0.9"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

dependencies {
    // The optional linked display uses the SDK supplied by Horizon OS.
    compileOnly("com.meta.metavr:metavr-os-jsdk:207")
}
