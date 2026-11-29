cmake_minimum_required(VERSION 3.22)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Windows: link the C++ runtime statically, so the built files also run on PCs without Visual Studio.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

project(KAHOL VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(KAHOL_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/JUCE" CACHE PATH "Path to the JUCE sources")
add_subdirectory("${KAHOL_JUCE_DIR}" JUCE EXCLUDE_FROM_ALL)

option(KAHOL_COPY_AFTER_BUILD "Install the plug-ins into the user's plug-in folders after building" ON)

juce_add_plugin(Kahol
    COMPANY_NAME "Kahol"
    BUNDLE_ID "com.kahol.cleanamprig"
    PLUGIN_MANUFACTURER_CODE Kahl
    PLUGIN_CODE Khl1
    FORMATS AU VST3 Standalone
    PRODUCT_NAME "KAHOL"
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/Assets/kahol-icon-1024.png"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD ${KAHOL_COPY_AFTER_BUILD}
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "KAHOL needs the audio input to hear your guitar."
    VST3_CATEGORIES Fx Distortion
    AU_MAIN_TYPE kAudioUnitType_Effect
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

juce_add_binary_data(KaholIRs SOURCES
    Assets/ir/1x12-mid-forward.wav
    Assets/ir/1x12-open-bright.wav
    Assets/ir/2x12-closed-tight.wav
    Assets/ir/4x12-closed-dark.wav)

target_sources(Kahol PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/StandaloneApp.cpp)

# The standalone app brings its own window (Source/StandaloneApp.cpp), so it can use the system's window frame and menu bar.
target_compile_definitions(Kahol PUBLIC
    JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_MODAL_LOOPS_PERMITTED=0)

# Windows: ASIO support for the standalone app, for low latency with an audio interface (headers ship with JUCE, GPLv3).
if(WIN32)
    target_compile_definitions(Kahol PUBLIC JUCE_ASIO=1)
endif()

target_link_libraries(Kahol
    PRIVATE
        juce::juce_audio_utils
        juce::juce_dsp
        KaholIRs
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
