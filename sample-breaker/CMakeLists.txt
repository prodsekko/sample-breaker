cmake_minimum_required(VERSION 3.22)

project(SampleBreaker VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    add_compile_options(/utf-8)
    # Static runtime: the plugin does not depend on the VC++ redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ---------------------------------------------------------------------------
# JUCE: use a local checkout if JUCE_DIR is given, otherwise download it.
# ---------------------------------------------------------------------------
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout (optional)")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.4
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

option(SB_BUILD_PLUGIN "Build the plugin (VST3 + Standalone)" ON)
option(SB_BUILD_CLI "Build the command line test tool" ON)

set(SB_ENGINE_SOURCES
    Source/Engine/OrtRuntime.cpp
    Source/Engine/MdxModel.cpp
    Source/Engine/Separator.cpp
    Source/Engine/AudioAnalysis.cpp
    Source/Engine/AudioIO.cpp
    Source/Engine/History.cpp
    Source/Engine/Paths.cpp
    Source/Engine/SeparationJob.cpp)

set(SB_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/Source
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/onnxruntime/include
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/pocketfft)

set(SB_DEFINES
    ORT_API_MANUAL_INIT=1
    POCKETFFT_NO_MULTITHREADING=1
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_USE_FLAC=1
    JUCE_USE_OGGVORBIS=1
    JUCE_USE_WINDOWS_MEDIA_FORMAT=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

# ---------------------------------------------------------------------------
# Plugin
# ---------------------------------------------------------------------------
if(SB_BUILD_PLUGIN)
    juce_add_plugin(SampleBreaker
        COMPANY_NAME "Sekko's Lab"
        COMPANY_WEBSITE ""
        BUNDLE_ID com.sekkoslab.samplebreaker
        PLUGIN_MANUFACTURER_CODE Skko
        PLUGIN_CODE Sbrk
        FORMATS VST3 Standalone
        PRODUCT_NAME "Sample-Breaker"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT FALSE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS FALSE
        VST3_CATEGORIES Instrument Tools
        COPY_PLUGIN_AFTER_BUILD FALSE)

    juce_add_binary_data(SampleBreakerAssets
        HEADER_NAME SBAssets.h
        NAMESPACE SBAssets
        SOURCES
            Resources/background.jpg
            Resources/fonts/CormorantGaramond-Light.ttf
            Resources/fonts/CormorantGaramond-Regular.ttf
            Resources/fonts/CormorantGaramond-LightItalic.ttf
            Resources/fonts/CormorantGaramond-Italic.ttf
            Resources/fonts/Jost-Light.ttf
            Resources/fonts/Jost-Regular.ttf)

    target_sources(SampleBreaker PRIVATE
        ${SB_ENGINE_SOURCES}
        Source/Plugin/PluginProcessor.cpp
        Source/Plugin/PluginEditor.cpp
        Source/UI/Theme.cpp
        Source/UI/Widgets.cpp
        Source/UI/TrackRow.cpp
        Source/UI/WaveformView.cpp)

    target_include_directories(SampleBreaker PRIVATE ${SB_INCLUDES})
    target_compile_definitions(SampleBreaker PUBLIC ${SB_DEFINES}
        JUCE_VST3_CAN_REPLACE_VST2=0)

    target_link_libraries(SampleBreaker
        PRIVATE
            SampleBreakerAssets
            juce::juce_audio_utils
            juce::juce_audio_formats
            juce::juce_gui_extra
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)

    if(UNIX AND NOT APPLE)
        target_link_libraries(SampleBreaker PRIVATE ${CMAKE_DL_LIBS})
    endif()
endif()

# ---------------------------------------------------------------------------
# CLI test tool: separates a file and prints BPM / key.
# ---------------------------------------------------------------------------
if(SB_BUILD_CLI)
    juce_add_console_app(sbcli PRODUCT_NAME "sbcli")
    target_sources(sbcli PRIVATE tools/sbcli.cpp ${SB_ENGINE_SOURCES})
    target_include_directories(sbcli PRIVATE ${SB_INCLUDES})
    target_compile_definitions(sbcli PRIVATE ${SB_DEFINES} JUCE_STANDALONE_APPLICATION=1)
    target_link_libraries(sbcli
        PRIVATE
            juce::juce_audio_formats
            juce::juce_audio_basics
            juce::juce_core
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags)
    if(UNIX AND NOT APPLE)
        target_link_libraries(sbcli PRIVATE ${CMAKE_DL_LIBS})
    endif()
endif()
