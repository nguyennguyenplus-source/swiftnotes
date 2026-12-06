cmake_minimum_required(VERSION 3.20)
project(SwiftNoteS VERSION 0.9.10 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(RUST_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../target/release" CACHE PATH "Directory containing swiftnote_ffi staticlib")

set(SWIFTNOTE_APP_CORE_SOURCES
    src/app/app.cpp
    src/app/object_editor.cpp
    src/app/toolbar.cpp
    src/app/settings_modal.cpp
    src/app/sidebar.cpp
)

if(WIN32)
    list(APPEND SWIFTNOTE_APP_CORE_SOURCES
        src/platform/win32/win32_diag.cpp
        src/platform/win32/win32_pdf.cpp
    )

    # Compile shared controller + WinRT PDF/diagnostics backend once and reuse across app & test binaries.
    add_library(swiftnote_app_core OBJECT ${SWIFTNOTE_APP_CORE_SOURCES})
    target_compile_definitions(swiftnote_app_core PRIVATE
        UNICODE
        _UNICODE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        SN_VERSION_STR="${PROJECT_VERSION}"
    )
    if(MSVC)
        target_compile_options(swiftnote_app_core PRIVATE /W4 /EHsc /utf-8 /O2)
    endif()
    target_include_directories(swiftnote_app_core PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )

    add_executable(SwiftNoteS WIN32
        $<TARGET_OBJECTS:swiftnote_app_core>
        src/platform/win32/d2d_renderer.cpp
        src/platform/win32/win32_audio.cpp
        src/platform/win32/win32_print.cpp
        src/platform/win32/win32_updater.cpp
        src/platform/win32/win32_main.cpp
        src/platform/win32/app.rc
        src/platform/win32/app.manifest
    )
    add_custom_command(TARGET SwiftNoteS POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts"
            "$<TARGET_FILE_DIR:SwiftNoteS>/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE"
            "$<TARGET_FILE_DIR:SwiftNoteS>/LICENSE"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../THIRD_PARTY_NOTICES.md"
            "$<TARGET_FILE_DIR:SwiftNoteS>/THIRD_PARTY_NOTICES.md"
    )
    target_compile_definitions(SwiftNoteS PRIVATE
        UNICODE
        _UNICODE
        NOMINMAX
        WIN32_LEAN_AND_MEAN
        SN_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        SN_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        SN_VERSION_PATCH=${PROJECT_VERSION_PATCH}
        SN_VERSION_STR="${PROJECT_VERSION}"
    )
    if(MSVC)
        target_compile_options(SwiftNoteS PRIVATE /W4 /EHsc /utf-8 /O2)
    endif()
    target_include_directories(SwiftNoteS PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
    target_link_libraries(SwiftNoteS PRIVATE
        "${RUST_LIB_DIR}/swiftnote_ffi.lib"
        d3d11
        d2d1
        dxguid
        dwrite
        dxgi
        dwmapi
        imm32
        user32
        gdi32
        shell32
        ole32
        advapi32
        ws2_32
        userenv
        bcrypt
        ntdll
        synchronization
        propsys
        runtimeobject
        windowsapp
        windowscodecs
        winmm
        comdlg32
        winhttp
    )

    add_executable(SwiftNoteS_Tests
        $<TARGET_OBJECTS:swiftnote_app_core>
        tests/phase2_pdf_tests.cpp
    )
    target_compile_definitions(SwiftNoteS_Tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(SwiftNoteS_Tests PRIVATE /W4 /EHsc /utf-8 /O2)
    endif()
    target_include_directories(SwiftNoteS_Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
    target_link_libraries(SwiftNoteS_Tests PRIVATE
        "${RUST_LIB_DIR}/swiftnote_ffi.lib"
        user32
        shell32
        ole32
        advapi32
        ws2_32
        userenv
        bcrypt
        ntdll
        synchronization
        propsys
        runtimeobject
        windowsapp
        windowscodecs
        winmm
        comdlg32
        winhttp
    )
elseif(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
    pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
    pkg_check_modules(PANGOCAIRO REQUIRED IMPORTED_TARGET pangocairo)
    pkg_check_modules(FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
    pkg_check_modules(POPPLER_GLIB REQUIRED IMPORTED_TARGET poppler-glib)

    set(SWIFTNOTE_SKIA_ROOT "" CACHE PATH "Optional path to Skia SDK for Tier-2 Skia+Vulkan Linux renderer")

    list(APPEND SWIFTNOTE_APP_CORE_SOURCES
        src/platform/linux/linux_gpu_backend.cpp
        src/platform/linux/linux_pdf.cpp
        src/platform/linux/linux_renderer.cpp
    )

    if(SWIFTNOTE_SKIA_ROOT AND EXISTS "${SWIFTNOTE_SKIA_ROOT}/include/core/SkCanvas.h")
        find_package(Vulkan REQUIRED)
        list(APPEND SWIFTNOTE_APP_CORE_SOURCES src/platform/linux/skia_vulkan_renderer.cpp)
    endif()

    add_library(swiftnote_app_core OBJECT ${SWIFTNOTE_APP_CORE_SOURCES})
    target_compile_definitions(swiftnote_app_core PRIVATE
        SN_VERSION_STR="${PROJECT_VERSION}"
    )
    target_compile_options(swiftnote_app_core PRIVATE -Wall -Wextra -O2)
    target_include_directories(swiftnote_app_core PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
    target_link_libraries(swiftnote_app_core PUBLIC
        PkgConfig::CAIRO
        PkgConfig::PANGOCAIRO
        PkgConfig::FONTCONFIG
        PkgConfig::POPPLER_GLIB
    )

    add_executable(SwiftNoteS
        $<TARGET_OBJECTS:swiftnote_app_core>
        src/platform/linux/linux_print.cpp
        src/platform/linux/linux_main.cpp
    )
    add_custom_command(TARGET SwiftNoteS POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts"
            "$<TARGET_FILE_DIR:SwiftNoteS>/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE"
            "$<TARGET_FILE_DIR:SwiftNoteS>/LICENSE"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../THIRD_PARTY_NOTICES.md"
            "$<TARGET_FILE_DIR:SwiftNoteS>/THIRD_PARTY_NOTICES.md"
    )
    target_compile_definitions(SwiftNoteS PRIVATE
        SN_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        SN_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        SN_VERSION_PATCH=${PROJECT_VERSION_PATCH}
        SN_VERSION_STR="${PROJECT_VERSION}"
    )
    target_compile_options(SwiftNoteS PRIVATE -Wall -Wextra -O2)
    target_include_directories(SwiftNoteS PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
    target_link_libraries(SwiftNoteS PRIVATE
        "${RUST_LIB_DIR}/libswiftnote_ffi.a"
        PkgConfig::GTK4
        PkgConfig::CAIRO
        PkgConfig::PANGOCAIRO
        PkgConfig::FONTCONFIG
        PkgConfig::POPPLER_GLIB
        pthread
        dl
        m
    )

    if(SWIFTNOTE_SKIA_ROOT AND EXISTS "${SWIFTNOTE_SKIA_ROOT}/include/core/SkCanvas.h")
        target_compile_definitions(swiftnote_app_core PRIVATE SWIFTNOTE_WITH_SKIA_VULKAN=1)
        target_include_directories(swiftnote_app_core PUBLIC "${SWIFTNOTE_SKIA_ROOT}")
        target_link_libraries(SwiftNoteS PRIVATE "${SWIFTNOTE_SKIA_ROOT}/out/Release/libskia.a" Vulkan::Vulkan)
    endif()

    add_executable(SwiftNoteS_Tests
        $<TARGET_OBJECTS:swiftnote_app_core>
        tests/linux_platform_tests.cpp
    )
    target_compile_options(SwiftNoteS_Tests PRIVATE -Wall -Wextra -O2)
    target_include_directories(SwiftNoteS_Tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
    target_link_libraries(SwiftNoteS_Tests PRIVATE
        "${RUST_LIB_DIR}/libswiftnote_ffi.a"
        PkgConfig::CAIRO
        PkgConfig::PANGOCAIRO
        PkgConfig::FONTCONFIG
        PkgConfig::POPPLER_GLIB
        pthread
        dl
        m
    )
else()
    message(FATAL_ERROR "Unsupported platform for SwiftNoteS native frontend.")
endif()
