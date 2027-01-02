// SPDX-License-Identifier: MPL-2.0
plugins {
    id("com.android.application") version "8.9.2"
}

val relay = providers.gradleProperty("relay").isPresent
val orbit = relay || providers.gradleProperty("orbit").isPresent

android {
    namespace = "io.github.homer1990.pastthebezel.room"
    compileSdk = 35
    ndkVersion = "27.2.12479018"
    defaultConfig {
        val revision = when {
            relay -> 16
            orbit -> 18
            else -> 10
        }
        val variant = when {
            relay -> "Relay"
            orbit -> "Reach$revision"
            else -> "Room"
        }
        applicationId = "io.github.homer1990.pastthebezel.${variant.lowercase()}"
        val label = if (orbit && !relay) "Orbit Reach 0.$revision" else variant
        manifestPlaceholders["ptbLabel"] = "Past the Bezel · $label"
        minSdk = 32
        targetSdk = 34
        versionCode = revision
        versionName = "0.$revision"
        ndk { abiFilters += "arm64-v8a" }
        externalNativeBuild {
            cmake {
                arguments += "-DPTB_ROOM=ON"
                arguments += if (relay) "-DPTB_RELAY=ON" else "-DPTB_RELAY=OFF"
                arguments += if (orbit) "-DPTB_ORBIT=ON" else "-DPTB_ORBIT=OFF"
            }
        }
    }
    if (!relay) sourceSets.getByName("main").assets.srcDir("../../android/src/main/assets")
    if (orbit) {
        for (build in listOf("debug", "release"))
            sourceSets.getByName(build).manifest.srcFile("src/depth/AndroidManifest.xml")
    }
    androidResources { noCompress += "mp4" }
    buildFeatures {
        buildConfig = true
        prefab = true
    }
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
