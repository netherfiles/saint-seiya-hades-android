plugins {
    id("com.android.application")
}

android {
    namespace = "com.nacho.cdzhades"
    compileSdk = 35
    ndkVersion = "27.3.13750724"
    buildToolsVersion = "35.0.0"

    defaultConfig {
        applicationId = "com.nacho.cdzhades"
        minSdk = 29
        targetSdk = 35
        versionCode = 6
        versionName = "0.4.2-br-perf"
        ndk { abiFilters += "arm64-v8a" }
        externalNativeBuild { cmake { arguments += listOf("-DANDROID_STL=c++_shared","-DCMAKE_BUILD_TYPE=Release") } }
    }
    externalNativeBuild { cmake { path = file("src/main/cpp/CMakeLists.txt"); version = "3.30.5" } }
    sourceSets { getByName("main").java.srcDir(rootProject.file("thirdparty/SDL3-3.4.14/android-project/app/src/main/java")) }
    packaging { jniLibs { useLegacyPackaging = true } }
    buildTypes {
        release {
            isMinifyEnabled = false
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
    packaging {
        resources.excludes += "/META-INF/{AL2.0,LGPL2.1}"
    }
}
