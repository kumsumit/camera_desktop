buildscript {
    repositories {
        google()
        mavenCentral()
    }

    dependencies {
        classpath("com.android.tools.build:gradle:9.5.1")
    }
}

allprojects {
    repositories {
        google()
        mavenCentral()
    }
}

plugins {
    id("com.android.library")
}

group = "com.hugocornellier.camera_desktop"
version = "1.0-SNAPSHOT"

android {
    namespace = "com.hugocornellier.camera_desktop"

    compileSdk = 37

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_25
        targetCompatibility = JavaVersion.VERSION_25
    }

    defaultConfig {
        minSdk = 24
    }
}
