plugins {
    id("com.android.application")
}

val releaseApplicationId = providers.gradleProperty("rcApplicationId")
    .orElse("com.rebelcitizens.vr")

android {
    namespace = "com.rebelcitizens.vr"
    compileSdk = 34
    ndkVersion = "26.3.11579264"

    defaultConfig {
        applicationId = releaseApplicationId.get()
        minSdk = 29
        targetSdk = 32
        versionCode = 105
        versionName = "1.0.5"

        ndk {
            abiFilters += listOf("arm64-v8a")
            debugSymbolLevel = "FULL"
        }

        externalNativeBuild {
            cmake {
                cppFlags += listOf("-std=c++20", "-O3", "-Wall", "-Wextra", "-Wno-unused-parameter", "-Wno-missing-field-initializers")
                arguments += listOf("-DANDROID_STL=c++_shared")
            }
        }
    }

    lint {
        checkReleaseBuilds = true
        abortOnError = true
        // Quest releases are intentionally arm64-only. Target SDK 32 matches
        // the Meta immersive-app baseline used by both package variants.
        disable += setOf(
            "ChromeOsAbiSupport",
            "ExpiredTargetSdkVersion",
            "GradleDependency",
        )
    }

    buildFeatures {
        prefab = true
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    buildTypes {
        release {
            isMinifyEnabled = false
            isShrinkResources = false
        }
        debug {
            isJniDebuggable = true
        }
    }

    externalNativeBuild {
        cmake {
            path = file("src/main/cpp/CMakeLists.txt")
            version = "3.22.1"
        }
    }

    packaging {
        jniLibs {
            // Keep native libraries uncompressed so zipalign can page-align
            // them for direct loading on Quest.
            useLegacyPackaging = false
        }
    }

    androidResources {
        noCompress += listOf("glb")
    }
}

dependencies {
    implementation("org.khronos.openxr:openxr_loader_for_android:1.1.38")
    implementation("com.squareup.okhttp3:okhttp:4.12.0")
}
