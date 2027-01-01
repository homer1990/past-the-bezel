// SPDX-License-Identifier: MPL-2.0
plugins {
    id("com.android.application") version "8.9.2"
}

android {
    namespace = "io.github.homer1990.pastthebezel.home"
    compileSdk = 35
    sourceSets.getByName("main").java.srcDir("../home-shared/src/main/java")
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "io.github.homer1990.pastthebezel.homecheck"
        minSdk = 32
        targetSdk = 35
        versionCode = 7
        versionName = "0.7"
        ndk { abiFilters += "arm64-v8a" }
    }
    buildFeatures { prefab = true }
    externalNativeBuild {
        cmake {
            path = file("CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

dependencies {
    // The OS supplies these classes. Bundling the stubs would break the test.
    compileOnly("com.meta.metavr:metavr-os-jsdk:207")
    implementation("org.khronos.openxr:openxr_loader_for_android:1.1.67")
}
