cmake_minimum_required(VERSION 3.21)

project(SolaraQt VERSION 1.8.9 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Network Multimedia)

qt_standard_project_setup(REQUIRES 6.5)
# QTP0004 是 Qt 6.8 才引入的策略；低版本（如 CI 里的 6.7.3 Android 包）不认，按版本守卫
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(appSolaraQt
    src/main.cpp
    src/MusicApi.h
    src/MusicApi.cpp
    src/OriginSocket.h
    src/OriginSocket.cpp
    src/Lyrics.h
    src/Lyrics.cpp
    src/PlayerController.h
    src/PlayerController.cpp
    src/LibraryStore.h
    src/LibraryStore.cpp
    src/SyncService.h
    src/SyncService.cpp
    src/AppSettings.h
    src/AppSettings.cpp
    src/SystemBar.h
    src/SystemBar.cpp
    src/BackKeyFilter.h
    src/BackKeyFilter.cpp
    src/MediaSession.h
    src/MediaSession.cpp
    src/AuthService.h
    src/AuthService.cpp
    src/AndroidStorage.h
    src/AndroidStorage.cpp
)

set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
# 图标资源别名固定为 assets/logo.png，QML 里按相对路径直接引用（必须在 add_qml_module 之前）
set_source_files_properties(qml/assets/logo.png PROPERTIES QT_RESOURCE_ALIAS "assets/logo.png")

qt_add_qml_module(appSolaraQt
    URI Solara
    VERSION 1.0
    QML_FILES
        qml/Main.qml
    qml/HomePage.qml
    qml/CoverStrip.qml
        qml/Theme.qml
        qml/TopBar.qml
        qml/BottomNav.qml
        qml/PlayPage.qml
        qml/MinePage.qml
        qml/SettingsPage.qml
        qml/PlayerBar.qml
        qml/QueueDrawer.qml
        qml/SearchOverlay.qml
        qml/FullLyrics.qml
        qml/SongRow.qml
        qml/Icon.qml
        qml/StorageSheet.qml
    RESOURCES
        qml/assets/logo.png
)

# README.md 打进资源，关于页的「版权与来源 / 免责声明」直接从这些章节读取
qt_add_resources(appSolaraQt "readme"
    PREFIX "/"
    FILES README.md
)

# 图标资源别名固定为 assets/logo.png，QML 里按相对路径直接引用
target_link_libraries(appSolaraQt PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    Qt6::Multimedia
)

set_target_properties(appSolaraQt PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

# Windows 版：图标 + 文件属性（版本/版权）
target_compile_definitions(appSolaraQt PRIVATE
    FEIXUE_APP_VERSION="${PROJECT_VERSION}")

if(WIN32)
    target_sources(appSolaraQt PRIVATE src/app.rc)
endif()

# ---------------- Android ----------------
if(ANDROID)
    set_target_properties(appSolaraQt PROPERTIES
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_PACKAGE_NAME "com.lkii.solara"
        QT_ANDROID_VERSION_NAME "1.8.9"
        QT_ANDROID_VERSION_CODE 26
        QT_ANDROID_MIN_SDK_VERSION 24
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_APP_NAME "飞雪音乐"
    )

    # Qt for Android 不带 OpenSSL：把 KDAB 预编译的 libssl_3/libcrypto_3 打进 APK，
    # 否则 HTTPS（接口 + 音频直链）会因 TLS 初始化失败全部走空。
    set(_openssl_dir "${CMAKE_CURRENT_SOURCE_DIR}/third_party/android_openssl/${CMAKE_ANDROID_ARCH_ABI}")
    if(EXISTS "${_openssl_dir}/libssl_3.so")
        set_target_properties(appSolaraQt PROPERTIES
            QT_ANDROID_EXTRA_LIBS "${_openssl_dir}/libssl_3.so;${_openssl_dir}/libcrypto_3.so")
    else()
        message(WARNING "missing OpenSSL for ABI ${CMAKE_ANDROID_ARCH_ABI}: HTTPS will fail")
    endif()
endif()
