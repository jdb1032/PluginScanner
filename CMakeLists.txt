cmake_minimum_required(VERSION 3.22)
project(PluginScanner VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ─────────────────────────────────────────────────────────────────────────────
# JUCE
# ─────────────────────────────────────────────────────────────────────────────
if(DEFINED JUCE_PATH)
    message(STATUS "[PluginScanner] Using local JUCE at: ${JUCE_PATH}")
    add_subdirectory("${JUCE_PATH}" "${CMAKE_BINARY_DIR}/JUCE")
else()
    message(STATUS "[PluginScanner] Fetching JUCE from GitHub …")
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        7.0.12
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# ─────────────────────────────────────────────────────────────────────────────
# VST2 SDK (optional)
# ─────────────────────────────────────────────────────────────────────────────
if(DEFINED VST2_SDK_PATH)
    message(STATUS "[PluginScanner] VST2 SDK at: ${VST2_SDK_PATH}")
    set(ENABLE_VST2 1)
    juce_set_vst2_sdk_path("${VST2_SDK_PATH}")
else()
    message(STATUS "[PluginScanner] VST2 SDK not provided — VST2 scanning disabled.")
    set(ENABLE_VST2 0)
endif()

# ─────────────────────────────────────────────────────────────────────────────
# AAX metadata scanning
#
# JUCE has no AAXPluginFormat host class — the AAX SDK is for plugin developers,
# not hosts, and loading AAX DLLs outside Pro Tools is undefined behaviour.
#
# We detect .aaxplugin bundles via directory search and read their metadata
# through Windows VERSIONINFO (GetFileVersionInfo / VerQueryValue) in
# AaxMetadataReader.h.  No SDK required.
# ─────────────────────────────────────────────────────────────────────────────
message(STATUS "[PluginScanner] AAX: bundle detection + VERSIONINFO metadata (no SDK required)")

# ─────────────────────────────────────────────────────────────────────────────
# GUI application target
# ─────────────────────────────────────────────────────────────────────────────
juce_add_gui_app(PluginScanner
    PRODUCT_NAME    "Plugin Scanner"
    COMPANY_NAME    "1032Studios"
    VERSION         "2.0.0"
)

juce_generate_juce_header(PluginScanner)

target_sources(PluginScanner PRIVATE
    # ── Entry point & window ─────────────────────────────────────────────────
    src/Main.cpp
    src/MainWindow.h
    src/MainComponent.cpp
    src/MainComponent.h

    # ── UI / data model ──────────────────────────────────────────────────────
    src/GroupedPluginModel.cpp
    src/GroupedPluginModel.h
    src/FailedPluginLogger.h
    src/AaxMetadataReader.cpp
    src/AaxMetadataReader.h

    # ── Persistence & logging ────────────────────────────────────────────────
    src/AppState.cpp
    src/AppState.h
    src/CrashLogger.cpp
    src/CrashLogger.h

    # ── Backend (unchanged) ──────────────────────────────────────────────────
    src/Scanner.cpp
    src/Scanner.h
    src/PluginExtractor.cpp
    src/PluginExtractor.h
    src/JsonWriter.cpp
    src/JsonWriter.h
    src/PluginDb.cpp
    src/PluginDb.h
)

target_include_directories(PluginScanner PRIVATE src)

# ─────────────────────────────────────────────────────────────────────────────
# Compile definitions
# ─────────────────────────────────────────────────────────────────────────────
target_compile_definitions(PluginScanner PRIVATE
    JUCE_PLUGINHOST_VST=${ENABLE_VST2}
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AAX=0        # JUCE has no AAX host format class

    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_FLAC=0
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0
    JUCE_LOG_ASSERTIONS=0

    SCANNER_VST2_ENABLED=${ENABLE_VST2}

    $<$<CONFIG:Debug>:JUCE_DEBUG=1>
    $<$<CONFIG:Release>:JUCE_DEBUG=0>
)

# ─────────────────────────────────────────────────────────────────────────────
# JUCE modules
# ─────────────────────────────────────────────────────────────────────────────
target_link_libraries(PluginScanner PRIVATE
    juce::juce_core
    juce::juce_events
    juce::juce_data_structures
    juce::juce_audio_basics
    juce::juce_audio_processors
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra

    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

# ─────────────────────────────────────────────────────────────────────────────
# Windows system libraries
# ─────────────────────────────────────────────────────────────────────────────
if(WIN32)
    target_link_libraries(PluginScanner PRIVATE
        ole32 oleaut32 uuid winmm
        version)   # GetFileVersionInfo / VerQueryValue for AAX metadata
endif()

# ─────────────────────────────────────────────────────────────────────────────
# MSVC settings
# ─────────────────────────────────────────────────────────────────────────────
if(MSVC)
    target_compile_options(PluginScanner PRIVATE
        /W4 /WX- /MP /utf-8 /bigobj /EHa
        /wd4100 /wd4127 /wd4244 /wd4267
    )
    set_property(TARGET PluginScanner PROPERTY
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
