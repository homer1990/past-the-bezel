// SPDX-License-Identifier: MPL-2.0
plugins {
    id("com.android.application") version "8.9.2"
}

android {
    namespace = "io.github.homer1990.pastthebezel.room"
    compileSdk = 35
    ndkVersion = "27.2.12479018"
    defaultConfig {
        applicationId = "io.github.homer1990.pastthebezel.room"
        minSdk = 32
        targetSdk = 34
        versionCode = 10
        versionName = "0.10"
        ndk { abiFilters += "arm64-v8a" }
        externalNativeBuild {
            cmake { arguments += "-DPTB_ROOM=ON" }
        }
    }
    sourceSets.getByName("main").assets.srcDir("../../android/src/main/assets")
    androidResources { noCompress += "mp4" }
    buildFeatures { prefab = true }
    externalNativeBuild {
        cmake {
            path = file("../../CMakeLists.txt")
            version = "3.22.1"
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

dependencies {
    implementation("org.khronos.openxr:openxr_loader_for_android:1.1.67")
    compileOnly("com.meta.metavr:metavr-os-jsdk:207")
}
