cmake_minimum_required(VERSION 3.22)

# Build a macOS binary that runs on macOS 11+ (Apple Silicon and Intel if you
# pass -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64").
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Kiln VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# JUCE: use a local checkout if you pass -DJUCE_DIR=/path/to/JUCE, otherwise
# download it automatically.
# ---------------------------------------------------------------------------
set(JUCE_DIR "" CACHE PATH "Optional path to a local JUCE checkout")

if(JUCE_DIR)
    add_subdirectory(${JUCE_DIR} ${CMAKE_BINARY_DIR}/JUCE)
else()
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.15
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(Kiln
    COMPANY_NAME                "Nolan Audio"
    BUNDLE_ID                   com.nolanaudio.kiln
    PLUGIN_MANUFACTURER_CODE    Nlan
    PLUGIN_CODE                 Kiln
    PRODUCT_NAME                "Kiln"
    FORMATS                     VST3 AU Standalone
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             Fx Distortion
    AU_MAIN_TYPE                kAudioUnitType_Effect
    COPY_PLUGIN_AFTER_BUILD     TRUE)

target_sources(Kiln PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/UI/SpectrumDisplay.cpp
    Source/UI/BandPanel.cpp
    Source/UI/KilnLookAndFeel.cpp)

target_include_directories(Kiln PRIVATE Source)

target_compile_definitions(Kiln PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(Kiln
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)

# Optional offline DSP tests: cmake -B build -DKILN_BUILD_TESTS=ON
option(KILN_BUILD_TESTS "Build the offline DSP test executable" OFF)
if(KILN_BUILD_TESTS)
    juce_add_console_app(KilnTests PRODUCT_NAME "KilnTests")
    target_sources(KilnTests PRIVATE
        tests/DspTests.cpp
        Source/PluginProcessor.cpp
        Source/PluginEditor.cpp
        Source/UI/SpectrumDisplay.cpp
        Source/UI/BandPanel.cpp
        Source/UI/KilnLookAndFeel.cpp)
    target_include_directories(KilnTests PRIVATE Source)
    target_compile_definitions(KilnTests PRIVATE
        JucePlugin_Name="Kiln" JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(KilnTests PRIVATE
        juce::juce_audio_utils juce::juce_dsp
        juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()
