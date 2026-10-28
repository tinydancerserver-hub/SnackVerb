cmake_minimum_required(VERSION 3.25)

project(SnackVerb VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if (MSVC)
    # Static runtime so the VST3 does not depend on the VC++ redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(SNACKVERB_BUILD_TESTS "Build Catch2 unit tests and the CPU benchmark" ON)
option(SNACKVERB_COPY_AFTER_BUILD "Copy the VST3 into the system plug-in folder after building (needs write access)" OFF)

include(FetchContent)
set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(SnackVerb
    COMPANY_NAME "The Snack Pack"
    COMPANY_WEBSITE "https://thesnackpack.example"
    BUNDLE_ID "com.thesnackpack.snackverb"
    PLUGIN_MANUFACTURER_CODE Snck
    PLUGIN_CODE SnVb
    FORMATS VST3 Standalone
    PRODUCT_NAME "SnackVerb"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Reverb
    COPY_PLUGIN_AFTER_BUILD ${SNACKVERB_COPY_AFTER_BUILD}
)

file(GLOB SNACKVERB_FACTORY_PRESETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Presets/Factory/*.xml)
juce_add_binary_data(SnackVerbPresetData
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${SNACKVERB_FACTORY_PRESETS}
)
set_target_properties(SnackVerbPresetData PROPERTIES POSITION_INDEPENDENT_CODE ON)

# GUI assets: logo and fonts (Luckiest Guy: Apache 2.0, Fredoka: OFL; licences in Assets/fonts).
juce_add_binary_data(SnackVerbAssets
    HEADER_NAME SnackAssets.h
    NAMESPACE SnackAssets
    SOURCES
        Assets/snackpack-logo.png
        Assets/fonts/LuckiestGuy-Regular.ttf
        Assets/fonts/Fredoka-Medium.ttf
        Assets/fonts/Fredoka-SemiBold.ttf
)
set_target_properties(SnackVerbAssets PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Shared between the plug-in and the test/benchmark executables.
add_library(SnackVerbShared INTERFACE)
target_include_directories(SnackVerbShared INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/Source)
target_compile_definitions(SnackVerbShared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
)
target_link_libraries(SnackVerbShared INTERFACE
    SnackVerbPresetData
    SnackVerbAssets
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
)

target_sources(SnackVerb PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginEditor.cpp
    Source/gui/Theme.cpp
    Source/gui/SnackLookAndFeel.cpp
    Source/gui/Controls.cpp
    Source/gui/ScopeDisplay.cpp
    Source/gui/PresetBar.cpp
    Source/gui/Faceplate.cpp
    Source/Parameters.cpp
    Source/presets/PresetManager.cpp
    Source/dsp/SnackVerbEngine.cpp
)
target_link_libraries(SnackVerb PRIVATE SnackVerbShared juce::juce_recommended_warning_flags)

configure_file(installer/version.iss.in ${CMAKE_BINARY_DIR}/installer/version.iss @ONLY)

if (SNACKVERB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
