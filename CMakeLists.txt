cmake_minimum_required(VERSION 3.22)

# The version is the single source of truth for the plugin's name and IDs.
# Every release bumps the minor version (1.1 -> 1.2). Each major.minor version becomes a separate plugin
# ("Pullup Selecta 1.2") with its own plugin code and bundle ID, so versions install and load side by side.
# The patch number (1.2.0 -> 1.2.1) is for rebuilds of the same version and replaces it in place.
project(PullupSelecta VERSION 1.17.0 LANGUAGES C CXX)

set(PS_VERSION_SHORT "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
set(PS_PRODUCT_NAME "Pullup Selecta ${PS_VERSION_SHORT}")
set(_ps_digits "0123456789abcdefghijklmnopqrstuvwxyz")
if(PROJECT_VERSION_MAJOR GREATER 35 OR PROJECT_VERSION_MINOR GREATER 35)
    message(FATAL_ERROR "Pullup Selecta's plugin code supports versions up to 35.35")
endif()
string(SUBSTRING "${_ps_digits}" ${PROJECT_VERSION_MAJOR} 1 _ps_major)
string(SUBSTRING "${_ps_digits}" ${PROJECT_VERSION_MINOR} 1 _ps_minor)
set(PS_PLUGIN_CODE "Ps${_ps_major}${_ps_minor}") # e.g. Ps11 for 1.1; 1.0 was PlSe
file(WRITE "${CMAKE_BINARY_DIR}/ps_version.txt" "${PS_VERSION_SHORT}")
file(WRITE "${CMAKE_BINARY_DIR}/ps_plugin_code.txt" "${PS_PLUGIN_CODE}") # for auval in CI

# Windows: link the C++ runtime statically, so the plugin loads on machines without the Visual C++ redistributable
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# MSVC reads sources as UTF-8 only with /utf-8 (the editor has non-ASCII labels such as · and ‹ ›)
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")

option(PS_BUILD_PLUGIN "Build the JUCE plugin (needs JUCE)" ON)
option(PS_BUILD_TESTS "Build the engine tests" ON)
option(PS_BUILD_AU "Also build an Audio Unit on macOS (for Logic and GarageBand)" ON)
set(PS_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout. Leave empty to download JUCE automatically.")

# ---------------------------------------------------------------------------
# Engine: plain C++, no JUCE. Shared by the plugin and the tests.
add_library(ps_engine STATIC
    Source/engine/Presets.cpp
    Source/engine/Sequencer.cpp
    Source/engine/Sampler.cpp
    Source/engine/Fills.cpp
    Source/engine/PatternTools.cpp
    Source/engine/PlaceholderKit.cpp)
target_include_directories(ps_engine PUBLIC Source/engine)
set_target_properties(ps_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(ps_engine PRIVATE -Wall -Wextra)
endif()

# Core-sample analysis (from Sample Chopper): finds every sound in a long recording and sorts it by type.
# Plain C++, no JUCE.
add_library(chopper_core STATIC
    Source/chopper/core/FrameAnalyzer.cpp
    Source/chopper/core/Segmenter.cpp
    Source/chopper/core/SoundClassifier.cpp
    Source/chopper/core/LevelMatcher.cpp
    Source/chopper/core/ChopperEngine.cpp)
target_include_directories(chopper_core PUBLIC Source/chopper/core)
set_target_properties(chopper_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_definitions(chopper_core PUBLIC _USE_MATH_DEFINES)
endif()

if(PS_BUILD_TESTS)
    enable_testing()
    add_executable(ps_engine_tests tests/EngineTests.cpp)
    target_link_libraries(ps_engine_tests PRIVATE ps_engine)
    add_test(NAME engine COMMAND ps_engine_tests)
    add_executable(chopper_tests tests/chopper/test_engine.cpp)
    target_link_libraries(chopper_tests PRIVATE chopper_core)
    add_test(NAME chopper COMMAND chopper_tests) # the recording analyser's own tests
endif()

# ---------------------------------------------------------------------------
# Plugin
if(PS_BUILD_PLUGIN)
    if(PS_JUCE_DIR)
        add_subdirectory(${PS_JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(JUCE
            GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
            GIT_TAG 9.0.6
            GIT_SHALLOW TRUE)
        FetchContent_MakeAvailable(JUCE)
    endif()

    set(PS_FORMATS VST3 Standalone)
    if(UNIX AND NOT APPLE)
        # Linux is only used for CI compile checks: VST3 only, no audio device backends.
        set(PS_FORMATS VST3)
    endif()
    if(APPLE AND PS_BUILD_AU)
        list(APPEND PS_FORMATS AU)
    endif()

    # Images used by the editor (the logo)
juce_add_binary_data(PullupAssets SOURCES assets/logo.png)

juce_add_plugin(PullupSelecta
        COMPANY_NAME "Omnico Audio"
        BUNDLE_ID com.omnicoaudio.pullupselecta.v${PROJECT_VERSION_MAJOR}-${PROJECT_VERSION_MINOR}
        VERSION ${PROJECT_VERSION}
        DESCRIPTION "UK garage drum sampler and step sequencer"
        PLUGIN_MANUFACTURER_CODE Omni
        PLUGIN_CODE ${PS_PLUGIN_CODE}
        FORMATS ${PS_FORMATS}
        PRODUCT_NAME "${PS_PRODUCT_NAME}"
        PLUGIN_NAME "${PS_PRODUCT_NAME}"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT TRUE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD TRUE
        HARDENED_RUNTIME_ENABLED TRUE # needed for notarisation once signing is set up
        AU_MAIN_TYPE kAudioUnitType_MusicDevice
        VST3_CATEGORIES Instrument Drum Sampler)

    target_sources(PullupSelecta PRIVATE
        Source/plugin/PluginProcessor.cpp
        Source/plugin/PluginEditor.cpp
        Source/plugin/CoreRecording.cpp
        Source/chopper/juce/ChopperSession.cpp)
    target_include_directories(PullupSelecta PRIVATE Source/chopper)

    target_compile_definitions(PullupSelecta PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_MODAL_LOOPS_PERMITTED=1) # only so the tests and snapshot tool can run a message loop; the plugin never opens a modal loop
    if(UNIX AND NOT APPLE)
        target_compile_definitions(PullupSelecta PUBLIC JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0 JUCE_USE_XRENDER=0)
    endif()

    target_link_libraries(PullupSelecta
        PRIVATE
            ps_engine
            chopper_core
            PullupAssets
            juce::juce_audio_utils
            juce::juce_audio_formats
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_lto_flags
            juce::juce_recommended_warning_flags)
endif()

if(PS_BUILD_PLUGIN AND PS_BUILD_TESTS)
    # Links against the plugin's shared code, which already contains the compiled JUCE modules.
    add_executable(ps_plugin_tests tests/PluginTests.cpp)
    target_include_directories(ps_plugin_tests PRIVATE $<TARGET_PROPERTY:PullupSelecta,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ps_plugin_tests PRIVATE $<TARGET_PROPERTY:PullupSelecta,COMPILE_DEFINITIONS>)
    target_include_directories(ps_plugin_tests PRIVATE tests)
    target_link_libraries(ps_plugin_tests PRIVATE PullupSelecta)
    add_test(NAME plugin COMMAND ps_plugin_tests)
endif()

option(PS_BUILD_SNAPSHOT "Build a tool that renders the editor to a PNG (for checking the layout without a DAW)" OFF)
if(PS_BUILD_PLUGIN AND PS_BUILD_SNAPSHOT)
    add_executable(ps_editor_snapshot tools/EditorSnapshot.cpp)
    target_include_directories(ps_editor_snapshot PRIVATE $<TARGET_PROPERTY:PullupSelecta,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ps_editor_snapshot PRIVATE $<TARGET_PROPERTY:PullupSelecta,COMPILE_DEFINITIONS>)
    target_include_directories(ps_editor_snapshot PRIVATE tests)
    target_link_libraries(ps_editor_snapshot PRIVATE PullupSelecta)
endif()
