cmake_minimum_required(VERSION 3.22)

project(PullupSelecta VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")

option(PS_BUILD_PLUGIN "Build the JUCE plugin (needs JUCE)" ON)
option(PS_BUILD_TESTS "Build the engine tests" ON)
option(PS_BUILD_AU "Also build an Audio Unit on macOS" OFF)
set(PS_JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout. Leave empty to download JUCE automatically.")

# ---------------------------------------------------------------------------
# Engine: plain C++, no JUCE. Shared by the plugin and the tests.
add_library(ps_engine STATIC
    Source/engine/Presets.cpp
    Source/engine/Sequencer.cpp
    Source/engine/Sampler.cpp
    Source/engine/Fills.cpp
    Source/engine/PlaceholderKit.cpp)
target_include_directories(ps_engine PUBLIC Source/engine)
set_target_properties(ps_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(NOT MSVC)
    target_compile_options(ps_engine PRIVATE -Wall -Wextra)
endif()

if(PS_BUILD_TESTS)
    enable_testing()
    add_executable(ps_engine_tests tests/EngineTests.cpp)
    target_link_libraries(ps_engine_tests PRIVATE ps_engine)
    add_test(NAME engine COMMAND ps_engine_tests)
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

    juce_add_plugin(PullupSelecta
        COMPANY_NAME "Omnico Audio"
        BUNDLE_ID com.omnicoaudio.pullupselecta
        PLUGIN_MANUFACTURER_CODE Omni
        PLUGIN_CODE PlSe
        FORMATS ${PS_FORMATS}
        PRODUCT_NAME "Pullup Selecta"
        IS_SYNTH TRUE
        NEEDS_MIDI_INPUT TRUE
        NEEDS_MIDI_OUTPUT FALSE
        IS_MIDI_EFFECT FALSE
        EDITOR_WANTS_KEYBOARD_FOCUS TRUE
        COPY_PLUGIN_AFTER_BUILD TRUE
        VST3_CATEGORIES Instrument Drum Sampler)

    target_sources(PullupSelecta PRIVATE
        Source/plugin/PluginProcessor.cpp
        Source/plugin/PluginEditor.cpp)

    target_compile_definitions(PullupSelecta PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_USE_MP3AUDIOFORMAT=1
        JUCE_DISPLAY_SPLASH_SCREEN=0)
    if(UNIX AND NOT APPLE)
        target_compile_definitions(PullupSelecta PUBLIC JUCE_ALSA=0 JUCE_JACK=0 JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0 JUCE_USE_XRENDER=0)
    endif()

    target_link_libraries(PullupSelecta
        PRIVATE
            ps_engine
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
    target_link_libraries(ps_plugin_tests PRIVATE PullupSelecta)
    add_test(NAME plugin COMMAND ps_plugin_tests)
endif()

option(PS_BUILD_SNAPSHOT "Build a tool that renders the editor to a PNG (for checking the layout without a DAW)" OFF)
if(PS_BUILD_PLUGIN AND PS_BUILD_SNAPSHOT)
    add_executable(ps_editor_snapshot tools/EditorSnapshot.cpp)
    target_include_directories(ps_editor_snapshot PRIVATE $<TARGET_PROPERTY:PullupSelecta,INCLUDE_DIRECTORIES>)
    target_compile_definitions(ps_editor_snapshot PRIVATE $<TARGET_PROPERTY:PullupSelecta,COMPILE_DEFINITIONS>)
    target_link_libraries(ps_editor_snapshot PRIVATE PullupSelecta)
endif()
