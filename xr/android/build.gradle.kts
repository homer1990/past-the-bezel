// SPDX-License-Identifier: MPL-2.0
plugins {
    id("com.android.application") version "8.7.3"
}

android {
    namespace = "io.github.homer1990.pastthebezel.card"
    compileSdk = 34
    ndkVersion = "27.2.12479018"

    defaultConfig {
        applicationId = "io.github.homer1990.pastthebezel.hingexr"
        minSdk = 32
        targetSdk = 34
        versionCode = 9
        versionName = "0.9"
        ndk { abiFilters += "arm64-v8a" }
    }
    androidResources { noCompress += "mp4" }
    buildFeatures { prefab = true }
    externalNativeBuild {
        cmake {
            path = file("../CMakeLists.txt")
            version = "3.22.1"
        }
    }
}

dependencies {
    implementation("org.khronos.openxr:openxr_loader_for_android:1.1.67")
}
