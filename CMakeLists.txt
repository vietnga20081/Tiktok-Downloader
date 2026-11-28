cmake_minimum_required(VERSION 3.21)
project(TikTokDownloader VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

option(TTD_STATIC_QT "Link against a static Qt6 toolchain" OFF)
set(TTD_EMBED_YTDLP_PATH "" CACHE FILEPATH "Optional standalone yt-dlp.exe to embed in Qt resources")
set(TTD_EMBED_FFMPEG_PATH "" CACHE FILEPATH "Optional standalone ffmpeg.exe to embed in Qt resources")
set(TTD_BUNDLE_YTDLP_PATH "" CACHE FILEPATH "Optional standalone yt-dlp.exe to pack into Single-EXE bundle")
set(TTD_BUNDLE_FFMPEG_PATH "" CACHE FILEPATH "Optional standalone ffmpeg.exe to pack into Single-EXE bundle")

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)

# Workaround for QTBUG-137687 on Xcode 16.3+ / macOS 26 SDK where Carbon AGL.framework was removed
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
    get_target_property(_ttd_gl_libs WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
    if(_ttd_gl_libs)
        string(REGEX REPLACE "-framework[ ;]+AGL" "" _ttd_gl_libs "${_ttd_gl_libs}")
        string(REGEX REPLACE "[^;]*AGL\\.framework" "" _ttd_gl_libs "${_ttd_gl_libs}")
        list(REMOVE_ITEM _ttd_gl_libs "" "AGL" "-framework AGL")
        set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES
            INTERFACE_LINK_LIBRARIES "${_ttd_gl_libs}"
        )
    endif()
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/GenerateRuntimeQrc.cmake)
ttd_generate_embedded_resources(TTD_GENERATED_QRC)

add_library(TikTokDownloaderCore STATIC
    src/core/VideoItem.h
    src/core/ScanTypes.h
    src/core/DownloadState.h
    src/core/DownloadState.cpp
    src/core/ProgressInfo.h
    src/core/DownloadOptions.h
    src/core/DownloadTask.h
    src/infrastructure/RuntimeLocator.h
    src/infrastructure/RuntimeLocator.cpp
    src/infrastructure/YtDlpProcess.h
    src/infrastructure/YtDlpProcess.cpp
    src/infrastructure/FfmpegProcess.h
    src/infrastructure/FfmpegProcess.cpp
    src/infrastructure/JsonParser.h
    src/infrastructure/JsonParser.cpp
    src/infrastructure/ProgressParser.h
    src/infrastructure/ProgressParser.cpp
    src/infrastructure/FileSystem.h
    src/infrastructure/FileSystem.cpp
    src/infrastructure/ArchiveRepository.h
    src/infrastructure/ArchiveRepository.cpp
    src/infrastructure/LogRotator.h
    src/infrastructure/LogRotator.cpp
    src/infrastructure/EmbeddedRuntimeExtractor.h
    src/infrastructure/EmbeddedRuntimeExtractor.cpp
    src/services/ScanService.h
    src/services/ScanService.cpp
    src/services/AudioProcessingService.h
    src/services/AudioProcessingService.cpp
    src/services/SettingsService.h
    src/services/SettingsService.cpp
    src/services/DownloadQueueService.h
    src/services/DownloadQueueService.cpp
    ${TTD_GENERATED_QRC}
)

target_link_libraries(TikTokDownloaderCore PUBLIC Qt6::Core)

target_include_directories(TikTokDownloaderCore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

set(TTD_WIN32_RC "")
if(WIN32)
    set(TTD_WIN32_RC "${CMAKE_CURRENT_SOURCE_DIR}/resources/app_win32.rc")
endif()

set(TTD_MACOS_ICON_ICNS "" CACHE FILEPATH "Optional .icns bundle icon for macOS")
set(TTD_MACOS_BUNDLE_SOURCES "")
if(APPLE AND TTD_MACOS_ICON_ICNS AND EXISTS "${TTD_MACOS_ICON_ICNS}")
    set(TTD_MACOS_BUNDLE_SOURCES "${TTD_MACOS_ICON_ICNS}")
    set_source_files_properties("${TTD_MACOS_ICON_ICNS}" PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
endif()

qt_add_executable(TikTokDownloader
    WIN32
    MACOSX_BUNDLE
    src/main.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/widgets/VideoRowWidget.h
    src/widgets/VideoRowWidget.cpp
    ${TTD_WIN32_RC}
    ${TTD_MACOS_BUNDLE_SOURCES}
)

target_link_libraries(TikTokDownloader PRIVATE
    TikTokDownloaderCore
    Qt6::Widgets
)

target_include_directories(TikTokDownloader PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

if(TTD_STATIC_QT AND MINGW)
    target_link_options(TikTokDownloader PRIVATE -static -static-libgcc -static-libstdc++)
endif()

function(apply_project_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4 /permissive-)
    else()
        target_compile_options(${target_name} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endfunction()

apply_project_warnings(TikTokDownloaderCore)
apply_project_warnings(TikTokDownloader)

set_target_properties(TikTokDownloader PROPERTIES
    OUTPUT_NAME "TikTokDownloader"
)

if(APPLE)
    set_target_properties(TikTokDownloader PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.viettools.tiktokdownloader"
        MACOSX_BUNDLE_BUNDLE_NAME "TikTok Downloader"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
    if(TTD_MACOS_BUNDLE_SOURCES)
        get_filename_component(TTD_ICNS_FILENAME "${TTD_MACOS_ICON_ICNS}" NAME)
        set_target_properties(TikTokDownloader PROPERTIES
            MACOSX_BUNDLE_ICON_FILE "${TTD_ICNS_FILENAME}"
        )
    endif()
    add_custom_command(TARGET TikTokDownloader POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_BUNDLE_CONTENT_DIR:TikTokDownloader>/Resources"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
            "$<TARGET_BUNDLE_CONTENT_DIR:TikTokDownloader>/Resources/THIRD_PARTY_NOTICES.txt"
        COMMENT "Copying THIRD_PARTY_NOTICES.txt into macOS .app Resources"
    )
else()
    # Copy license notices next to built executable
    add_custom_command(TARGET TikTokDownloader POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
            "$<TARGET_FILE_DIR:TikTokDownloader>/THIRD_PARTY_NOTICES.txt"
        COMMENT "Copying THIRD_PARTY_NOTICES.txt to build output"
    )
endif()

if(UNIX AND NOT APPLE)
    include(GNUInstallDirs)
    install(TARGETS TikTokDownloader
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/tiktokdownloader.desktop"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
    )
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/resources/app_icon.png"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps"
        RENAME "tiktokdownloader.png"
    )
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/tiktokdownloader"
    )
endif()

# Phase 5: Native Win32 Static Self-Extracting Single-EXE Launcher & Packer
if(WIN32 AND NOT TTD_STATIC_QT)
    find_library(TTD_STATIC_ZLIB NAMES libz.a z)
    if(TTD_STATIC_ZLIB)
        add_executable(SingleExeStub WIN32
            src/bootstrap/SingleExeFormat.h
            src/bootstrap/SingleExeStub.cpp
            ${TTD_WIN32_RC}
        )
        target_include_directories(SingleExeStub PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
        )
        target_link_libraries(SingleExeStub PRIVATE
            "${TTD_STATIC_ZLIB}"
            bcrypt
            shell32
            user32
        )
        if(MINGW)
            target_link_options(SingleExeStub PRIVATE -static -static-libgcc -static-libstdc++)
        endif()
        apply_project_warnings(SingleExeStub)

        qt_add_executable(TikTokBundlePacker
            src/bootstrap/SingleExeFormat.h
            src/bootstrap/BundlePacker.cpp
        )
        target_include_directories(TikTokBundlePacker PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/src
        )
        target_link_libraries(TikTokBundlePacker PRIVATE Qt6::Core)
        set_target_properties(TikTokBundlePacker PROPERTIES WIN32_EXECUTABLE OFF)
        apply_project_warnings(TikTokBundlePacker)

        get_filename_component(TTD_COMPILER_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
        set(TTD_SINGLE_EXE_OUT "${CMAKE_CURRENT_BINARY_DIR}/dist/TikTokDownloader-Portable.exe")

        set(TTD_PACKER_EXTRA_ARGS "")
        set(TTD_BUNDLE_YTDLP "${TTD_BUNDLE_YTDLP_PATH}")
        if(NOT TTD_BUNDLE_YTDLP)
            set(TTD_BUNDLE_YTDLP "${TTD_EMBED_YTDLP_PATH}")
        endif()
        if(NOT TTD_BUNDLE_YTDLP AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/runtime/yt-dlp.exe")
            set(TTD_BUNDLE_YTDLP "${CMAKE_CURRENT_SOURCE_DIR}/vendor/runtime/yt-dlp.exe")
        endif()
        if(TTD_BUNDLE_YTDLP)
            list(APPEND TTD_PACKER_EXTRA_ARGS "--ytdlp" "${TTD_BUNDLE_YTDLP}")
        endif()

        set(TTD_BUNDLE_FFMPEG "${TTD_BUNDLE_FFMPEG_PATH}")
        if(NOT TTD_BUNDLE_FFMPEG)
            set(TTD_BUNDLE_FFMPEG "${TTD_EMBED_FFMPEG_PATH}")
        endif()
        if(NOT TTD_BUNDLE_FFMPEG AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vendor/runtime/ffmpeg.exe")
            set(TTD_BUNDLE_FFMPEG "${CMAKE_CURRENT_SOURCE_DIR}/vendor/runtime/ffmpeg.exe")
        elseif(NOT TTD_BUNDLE_FFMPEG AND EXISTS "C:/FFmpeg/bin/ffmpeg.exe")
            set(TTD_BUNDLE_FFMPEG "C:/FFmpeg/bin/ffmpeg.exe")
        endif()
        if(TTD_BUNDLE_FFMPEG)
            list(APPEND TTD_PACKER_EXTRA_ARGS "--ffmpeg" "${TTD_BUNDLE_FFMPEG}")
        endif()

        add_custom_target(package_single_exe
            DEPENDS TikTokDownloader SingleExeStub TikTokBundlePacker
            COMMAND "$<TARGET_FILE:TikTokBundlePacker>"
                --stub "$<TARGET_FILE:SingleExeStub>"
                --app "$<TARGET_FILE:TikTokDownloader>"
                --notices "${CMAKE_CURRENT_SOURCE_DIR}/THIRD_PARTY_NOTICES.txt"
                --compiler-bin "${TTD_COMPILER_BIN_DIR}"
                --stage "${CMAKE_CURRENT_BINARY_DIR}/bundle_stage"
                --out "${TTD_SINGLE_EXE_OUT}"
                ${TTD_PACKER_EXTRA_ARGS}
            COMMENT "Building verified Single-EXE distribution: ${TTD_SINGLE_EXE_OUT}"
            VERBATIM
        )
    endif()
endif()

option(BUILD_TESTING "Build automated unit tests" ON)
if(BUILD_TESTING)
    enable_testing()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)

    qt_add_executable(TikTokDownloaderTests
        tests/tst_scanner.cpp
    )
    target_link_libraries(TikTokDownloaderTests PRIVATE
        TikTokDownloaderCore
        Qt6::Test
    )
    apply_project_warnings(TikTokDownloaderTests)
    set_target_properties(TikTokDownloaderTests PROPERTIES WIN32_EXECUTABLE OFF)
    add_test(NAME ScannerUnitTests COMMAND TikTokDownloaderTests)

    qt_add_executable(TikTokDownloaderDownloadTests
        tests/tst_download.cpp
    )
    target_link_libraries(TikTokDownloaderDownloadTests PRIVATE
        TikTokDownloaderCore
        Qt6::Test
    )
    apply_project_warnings(TikTokDownloaderDownloadTests)
    set_target_properties(TikTokDownloaderDownloadTests PROPERTIES WIN32_EXECUTABLE OFF)
    add_test(NAME DownloadUnitTests COMMAND TikTokDownloaderDownloadTests)

    qt_add_executable(TikTokDownloaderPhase4Tests
        tests/tst_phase4.cpp
    )
    target_link_libraries(TikTokDownloaderPhase4Tests PRIVATE
        TikTokDownloaderCore
        Qt6::Test
    )
    apply_project_warnings(TikTokDownloaderPhase4Tests)
    set_target_properties(TikTokDownloaderPhase4Tests PROPERTIES WIN32_EXECUTABLE OFF)
    add_test(NAME Phase4UnitTests COMMAND TikTokDownloaderPhase4Tests)

    qt_add_executable(TikTokDownloaderPhase5Tests
        tests/tst_phase5.cpp
    )
    target_link_libraries(TikTokDownloaderPhase5Tests PRIVATE
        TikTokDownloaderCore
        Qt6::Test
    )
    apply_project_warnings(TikTokDownloaderPhase5Tests)
    set_target_properties(TikTokDownloaderPhase5Tests PROPERTIES WIN32_EXECUTABLE OFF)
    add_test(NAME Phase5UnitTests COMMAND TikTokDownloaderPhase5Tests)
endif()
