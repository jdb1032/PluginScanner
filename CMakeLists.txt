cmake_minimum_required(VERSION 3.22)

project(PluginScanner VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ─────────────────────────────────────────────────────────────────────────────
# JUCE acquisition
#
# Priority order:
#   1. -DJUCE_PATH=<path>   → use a local JUCE checkout
#   2. FetchContent          → clone from GitHub (requires internet on first run)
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
        GIT_TAG        7.0.12          # pin to a stable release
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# ─────────────────────────────────────────────────────────────────────────────
# VST2 SDK (optional)
#
# VST2 support requires the Steinberg VST2 SDK (vstsdk2.4).
# Point -DVST2_SDK_PATH=<path> to the folder containing "pluginterfaces/vst2.x/aeffect.h".
# Without it, VST2 scanning is disabled automatically.
# ─────────────────────────────────────────────────────────────────────────────
if(DEFINED VST2_SDK_PATH)
    message(STATUS "[PluginScanner] VST2 SDK found at: ${VST2_SDK_PATH}")
    set(ENABLE_VST2 1)
    juce_set_vst2_sdk_path("${VST2_SDK_PATH}")
else()
    message(STATUS "[PluginScanner] VST2 SDK not provided — VST2 scanning disabled.")
    set(ENABLE_VST2 0)
endif()

# ─────────────────────────────────────────────────────────────────────────────
# Console application target
# ─────────────────────────────────────────────────────────────────────────────
juce_add_console_app(PluginScanner
    PRODUCT_NAME    "PluginScanner"
    COMPANY_NAME    "1032Studios"
    VERSION         "1.0.0"
)

juce_generate_juce_header(PluginScanner) 

target_sources(PluginScanner PRIVATE
    src/main.cpp
    src/Scanner.cpp
    src/Scanner.h
    src/PluginExtractor.cpp
    src/PluginExtractor.h
    src/JsonWriter.cpp
    src/JsonWriter.h
)

target_include_directories(PluginScanner PRIVATE src)

# ─────────────────────────────────────────────────────────────────────────────
# Compile definitions
# ─────────────────────────────────────────────────────────────────────────────
target_compile_definitions(PluginScanner PRIVATE
    # Plugin host support
    JUCE_PLUGINHOST_VST=${ENABLE_VST2}      # VST2 — requires VST2 SDK
    JUCE_PLUGINHOST_VST3=1                  # VST3 — SDK bundled with JUCE
    JUCE_PLUGINHOST_AAX=0                   # AAX  — requires Avid AAX SDK

    # Disable unneeded subsystems to keep the binary lean
    JUCE_USE_CURL=0
    JUCE_WEB_BROWSER=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_FLAC=0
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0

    # Suppress assertions firing inside misbehaving plugins
    JUCE_LOG_ASSERTIONS=0

    # Feature flag for our own code
    SCANNER_VST2_ENABLED=${ENABLE_VST2}

    $<$<CONFIG:Debug>:JUCE_DEBUG=1>
    $<$<CONFIG:Release>:JUCE_DEBUG=0>
)

# ─────────────────────────────────────────────────────────────────────────────
# Link JUCE modules
# ─────────────────────────────────────────────────────────────────────────────
target_link_libraries(PluginScanner PRIVATE
    juce::juce_core
    juce::juce_events
    juce::juce_data_structures
    juce::juce_audio_basics
    juce::juce_audio_processors   # AudioPluginFormatManager, KnownPluginList, etc.

    # Recommended JUCE default flags
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
    juce::juce_recommended_warning_flags
)

# ─────────────────────────────────────────────────────────────────────────────
# Windows-specific: link against required system libraries
# ─────────────────────────────────────────────────────────────────────────────
if(WIN32)
    target_link_libraries(PluginScanner PRIVATE
        ole32 oleaut32 uuid winmm
    )
endif()

# ─────────────────────────────────────────────────────────────────────────────
# MSVC-specific settings for VS 2022
# ─────────────────────────────────────────────────────────────────────────────
if(MSVC)
    target_compile_options(PluginScanner PRIVATE
        /W4         # High warning level
        /WX-        # Warnings are NOT errors (plugins may trigger benign warnings)
        /MP         # Multi-processor compilation
        /utf-8      # Source/execution charset = UTF-8
        /bigobj     # Larger object files (JUCE is large)
        /EHa        # Enable SEH exceptions — critical for catching plugin crashes
    )
    # Suppress common noisy warnings from JUCE internals
    target_compile_options(PluginScanner PRIVATE
        /wd4100     # unreferenced formal parameter
        /wd4127     # conditional expression is constant
        /wd4244     # conversion, possible loss of data
        /wd4267     # conversion from size_t
    )
    # Use the statically-linked CRT so the .exe is self-contained
    set_property(TARGET PluginScanner PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
