cmake_minimum_required(VERSION 3.22)
project(GMaster VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(JUCE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to a JUCE 9 checkout")
if(NOT EXISTS "${JUCE_PATH}/CMakeLists.txt")
    message(FATAL_ERROR "JUCE not found at ${JUCE_PATH}. Clone JUCE there or pass -DJUCE_PATH=<path-to-JUCE>.")
endif()
add_subdirectory(${JUCE_PATH} ${CMAKE_BINARY_DIR}/JUCE)

set(GM_SOURCES
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp)

set(GM_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

juce_add_plugin(GMaster
    COMPANY_NAME "G-Master Audio"
    PLUGIN_MANUFACTURER_CODE GmAu
    PLUGIN_CODE Gms1
    FORMATS VST3
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx Mastering Dynamics EQ
    PRODUCT_NAME "G-Master")

target_sources(GMaster PRIVATE ${GM_SOURCES})
target_compile_definitions(GMaster PUBLIC ${GM_DEFS})
target_link_libraries(GMaster
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)

# Offline self-test: DSP assertions, auto-master convergence, kick/bass check, UI snapshot.
juce_add_console_app(GMasterTest PRODUCT_NAME "GMasterTest")
target_sources(GMasterTest PRIVATE ${GM_SOURCES} Source/TestMain.cpp)
target_compile_definitions(GMasterTest PRIVATE ${GM_DEFS})
target_link_libraries(GMasterTest
    PRIVATE juce::juce_audio_utils juce::juce_dsp
    PUBLIC juce::juce_recommended_config_flags)
