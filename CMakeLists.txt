cmake_minimum_required(VERSION 3.22)

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" ALPHA_XCLIP_VERSION LIMIT_COUNT 1)
string(STRIP "${ALPHA_XCLIP_VERSION}" ALPHA_XCLIP_VERSION)

if(APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")
    if(NOT CMAKE_OSX_ARCHITECTURES)
        set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "Universal binary")
    endif()
endif()

# Static MSVC runtime: no Visual C++ redistributable needed on the user's machine
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(AlphaXClip VERSION ${ALPHA_XCLIP_VERSION} LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(ALPHA_XCLIP_BUILD_TESTS "Build the offline test/benchmark tool" OFF)

# JUCE: use a local checkout if given (-DJUCE_DIR=...), otherwise download it
set(JUCE_DIR "" CACHE PATH "Path to a local JUCE checkout")
if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} JUCE EXCLUDE_FROM_ALL)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG 8.0.10
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(JUCE)
endif()

if(NOT DEFINED ALPHA_XCLIP_FORMATS)
    if(APPLE)
        set(ALPHA_XCLIP_FORMATS VST3 AU)
    else()
        set(ALPHA_XCLIP_FORMATS VST3)
    endif()
endif()

juce_add_plugin(AlphaXClip
    PRODUCT_NAME "Alpha XClip"
    COMPANY_NAME "Alpha"
    COMPANY_WEBSITE "https://github.com/djfabiobachata/Alpha-XClip"
    BUNDLE_ID "com.alpha.xclip"
    PLUGIN_MANUFACTURER_CODE Alph
    PLUGIN_CODE AXcl
    FORMATS ${ALPHA_XCLIP_FORMATS}
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Dynamics Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect
    DESCRIPTION "Mastering clipper and multiband saturator"
    HARDENED_RUNTIME_ENABLED TRUE)

juce_add_binary_data(AlphaXClipData
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES
        Resources/Fonts/Anton-Regular.ttf
        Resources/Fonts/AnonymousPro-Bold.ttf
        Resources/Fonts/FiraSans-SemiBold.ttf)

set(ALPHA_XCLIP_DSP_SOURCES
    Source/PluginProcessor.cpp
    Source/Presets.cpp)

set(ALPHA_XCLIP_GUI_SOURCES
    Source/PluginEditor.cpp
    Source/AlphaLookAndFeel.cpp
    Source/Displays.cpp)

target_sources(AlphaXClip PRIVATE ${ALPHA_XCLIP_DSP_SOURCES} ${ALPHA_XCLIP_GUI_SOURCES})

set(ALPHA_XCLIP_DEFINITIONS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    JUCE_STRICT_REFCOUNTEDPOINTER=1
    JUCE_SILENCE_XCODE_15_LINKER_WARNING=1
    # Lets macOS repaint only the small regions that changed (meters, scope)
    # instead of merging them into one big dirty rectangle.
    JUCE_COREGRAPHICS_RENDER_WITH_MULTIPLE_PAINT_CALLS=1)

target_compile_definitions(AlphaXClip PUBLIC ${ALPHA_XCLIP_DEFINITIONS})

target_link_libraries(AlphaXClip
    PRIVATE
        AlphaXClipData
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

if(ALPHA_XCLIP_BUILD_TESTS)
    juce_add_console_app(AlphaXClipTests PRODUCT_NAME "AlphaXClipTests")
    target_sources(AlphaXClipTests PRIVATE
        Tests/TestMain.cpp
        ${ALPHA_XCLIP_DSP_SOURCES}
        ${ALPHA_XCLIP_GUI_SOURCES})
    target_compile_definitions(AlphaXClipTests PRIVATE
        ${ALPHA_XCLIP_DEFINITIONS}
        JucePlugin_Name="Alpha XClip"
        JucePlugin_VersionString="${ALPHA_XCLIP_VERSION}"
        JucePlugin_Manufacturer="Alpha"
        JucePlugin_IsSynth=0
        JucePlugin_WantsMidiInput=0
        JucePlugin_ProducesMidiOutput=0
        JucePlugin_IsMidiEffect=0
        JucePlugin_EditorRequiresKeyboardFocus=0
        JucePlugin_Enable_ARA=0
        ALPHA_TEST_BUILD=1)
    target_link_libraries(AlphaXClipTests PRIVATE
        AlphaXClipData
        juce::juce_audio_processors
        juce::juce_gui_extra
        juce::juce_dsp
        juce::juce_recommended_config_flags)
endif()
