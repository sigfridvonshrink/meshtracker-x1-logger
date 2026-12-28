// Copyright 2026 sigfridvonshrink
// SPDX-License-Identifier: Apache-2.0
// MeshTracker X1 Sync (spec/app.md): gives the X1 its orbits, its time and its place whenever it shows itself.
plugins {
    id("com.android.application") version "9.5.3"
    // Compose's compiler; its Kotlin version also replaces the one AGP brings (2.2.10), for the current Compose
    id("org.jetbrains.kotlin.plugin.compose") version "2.5.0"
}

android {
    namespace = "io.github.sigfridvonshrink.meshtrackerx1sync"
    compileSdk = 36
    buildToolsVersion = "36.1.0"
    defaultConfig {
        applicationId = "io.github.sigfridvonshrink.meshtrackerx1sync"
        minSdk = 33 // Android 13: the companion-device service knows a pairing by its number (RUL-app_android_13_or_higher)
        targetSdk = 36
        versionCode = 19
        versionName = "2.0.5"
    }
    // A release's own key, from the environment (.github/workflows/release.yml); without it the computer's test key, so that anybody's
    // build can be installed.
    val keystore = providers.environmentVariable("X1_KEYSTORE").orNull
    signingConfigs {
        if (keystore != null) create("release") {
            storeFile = file(keystore)
            storePassword = providers.environmentVariable("X1_KEYSTORE_PASSWORD").get()
            keyAlias = providers.environmentVariable("X1_KEY_ALIAS").get()
            keyPassword = providers.environmentVariable("X1_KEYSTORE_PASSWORD").get()
        }
    }
    val releaseKey = signingConfigs.getByName(if (keystore != null) "release" else "debug")
    // On lines of their own: F-Droid takes the signing lines out to build the app unsigned.
    buildTypes {
        release {
            signingConfig = releaseKey
            // Only the code and the resources the app uses: without it the libraries come whole, about ten times the size.
            isMinifyEnabled = true
            isShrinkResources = true
            proguardFiles(getDefaultProguardFile("proguard-android-optimize.txt"), "proguard-rules.pro")
            // No note of the checkout in the file: it would be another on another machine.
            vcsInfo { include = false }
        }
    }
    // The libraries' native code as it comes, never stripped: stripping takes an NDK, which one machine has and another
    // not, and the file must be the same wherever it is built (F-Droid builds it again and checks the release's signature
    // on its own build).
    packaging { jniLibs { keepDebugSymbols += "**/*.so" } }
    // Without the list of libraries the plugin adds encrypted for Google: it makes two builds of the same source differ.
    dependenciesInfo {
        includeInApk = false
        includeInBundle = false
    }
    buildFeatures { compose = true }
    testOptions { unitTests.isReturnDefaultValues = true }
}

// The libraries' start-up profile is compiled differently with the number of processor cores: left out, for the same reason.
tasks.configureEach { if (name.contains("ArtProfile")) enabled = false }

dependencies {
    val bom = platform("androidx.compose:compose-bom:2026.06.01")
    implementation(bom)
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.ui:ui")
    implementation("androidx.core:core:1.17.0") // the export's FileProvider
    implementation("androidx.activity:activity-compose:1.12.4")
    implementation("org.jetbrains.kotlinx:kotlinx-coroutines-android:1.11.0")
    testImplementation("junit:junit:4.13.2")
}
