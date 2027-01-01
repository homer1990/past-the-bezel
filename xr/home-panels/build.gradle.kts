// SPDX-License-Identifier: MPL-2.0
plugins {
    id("com.android.application") version "8.9.2"
}

android {
    namespace = "io.github.homer1990.pastthebezel.trio"
    compileSdk = 35

    defaultConfig {
        applicationId = "io.github.homer1990.pastthebezel.trio"
        minSdk = 32
        targetSdk = 35
        versionCode = 8
        versionName = "0.8"
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}
