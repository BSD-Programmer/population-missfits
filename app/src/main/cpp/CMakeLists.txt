cmake_minimum_required(VERSION 3.22.1)
project(rebel_citizens LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CORE_SOURCES
    asset_catalog.cpp
    character_skin.cpp
    customs_map.cpp
    battle_gameplay.cpp
    battle_controls_panel.cpp
    hud_bitmap_font.cpp
    cyberpunk_visual_preset.cpp
    gltf_loader.cpp
    map_builder.cpp
    pbr_pipeline.cpp
)

if(ANDROID)
    find_package(OpenXR REQUIRED CONFIG)

    add_library(native_app_glue STATIC
        ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c
    )
    target_include_directories(native_app_glue PUBLIC
        ${ANDROID_NDK}/sources/android/native_app_glue
    )

    # Export ANativeActivity_onCreate so Meta Quest NativeActivity launches cleanly
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -u ANativeActivity_onCreate")

    add_library(rebel_citizens SHARED
        ${CORE_SOURCES}
        gles3_renderer.cpp
        quest_openxr_main.cpp
    )

    target_include_directories(rebel_citizens PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${ANDROID_NDK}/sources/android/native_app_glue
    )

    target_link_libraries(rebel_citizens
        native_app_glue
        OpenXR::openxr_loader
        android
        EGL
        GLESv3
        log
    )
else()
    # Host Linux Test & Simulation Executable to verify all gameplay, customs, and character systems
    add_executable(rebel_citizens_tests
        ${CORE_SOURCES}
        host_test_runner.cpp
    )
    target_include_directories(rebel_citizens_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
    )
    target_compile_definitions(rebel_citizens_tests PRIVATE
        RC_SOURCE_ROOT="${CMAKE_CURRENT_SOURCE_DIR}/../../../.."
    )
endif()
