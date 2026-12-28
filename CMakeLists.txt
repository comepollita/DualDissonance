cmake_minimum_required(VERSION 3.22)

project(DualDissonance VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Export compile_commands.json for IDE tooling
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BUILD_DSP_TESTS "Build standalone C++ DSP unit tests" ON)

# Fetch JUCE 8 automatically if not already provided via JUCE_DIR
if(DEFINED JUCE_DIR AND EXISTS "${JUCE_DIR}/CMakeLists.txt")
    add_subdirectory("${JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")
else()
    include(FetchContent)
    FetchContent_Declare(
        JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        8.0.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(JUCE)
endif()

# Format selection:
#  - macOS builds VST3 + AU + Standalone
#  - Windows / Linux build VST3 + Standalone (AU is Apple-only)
set(PLUGIN_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND PLUGIN_FORMATS AU)
endif()

# Embed cleaned gothic background artwork directly inside the plugin binary
juce_add_binary_data(DualDissonanceAssets
    SOURCES
        Resources/background.png
)

juce_add_plugin(DualDissonance
    COMPANY_NAME                "DualDissonance"
    BUNDLE_ID                   "com.dualdissonance.plugin"
    IS_SYNTH                    FALSE
    NEEDS_MIDI_INPUT            FALSE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    PLUGIN_MANUFACTURER_CODE    DdAu
    PLUGIN_CODE                 Ddsp
    FORMATS                     ${PLUGIN_FORMATS}
    PRODUCT_NAME                "Dual Dissonance"
    VST3_CATEGORIES             "Fx" "Pitch Shift" "Guitar"
    AU_MAIN_TYPE                kAudioUnitType_Effect
)

target_sources(DualDissonance
    PRIVATE
        Source/PluginProcessor.cpp
        Source/PluginProcessor.h
        Source/Parameters/ParameterLayout.h
        Source/DSP/TempoSync.h
        Source/DSP/UnipolarLFO.h
        Source/DSP/AntiAliasFilter.h
        Source/DSP/GainNormalizer.h
        Source/DSP/PitchShifterVoice.h
        Source/DSP/DissonanceEngine.h
        Source/UI/DissonanceLookAndFeel.cpp
        Source/UI/DissonanceLookAndFeel.h
        Source/UI/PluginEditor.cpp
        Source/UI/PluginEditor.h
)

target_include_directories(DualDissonance
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/Source"
)

target_compile_definitions(DualDissonance
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
)

target_link_libraries(DualDissonance
    PRIVATE
        DualDissonanceAssets
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

if(BUILD_DSP_TESTS)
    enable_testing()
    add_executable(DualDissonanceDSPTests Tests/dsp_unit_tests.cpp)
    target_include_directories(DualDissonanceDSPTests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/Source")
    if(MSVC)
        target_compile_options(DualDissonanceDSPTests PRIVATE /W4 /O2)
    else()
        target_compile_options(DualDissonanceDSPTests PRIVATE -Wall -Wextra -O2)
    endif()
    add_test(NAME DSPUnitTests COMMAND DualDissonanceDSPTests)
endif()
