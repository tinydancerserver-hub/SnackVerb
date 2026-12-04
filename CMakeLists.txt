cmake_minimum_required(VERSION 3.25)

# Universal binary and deployment target must be set before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")
if (APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "macOS architectures")
endif()

project(SnackVerb VERSION 1.2.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

if (MSVC)
    # Static runtime: the plug-in doesn't need the VC++ redistributable.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(SNACKVERB_BUILD_TESTS "Build the unit tests and the CPU benchmark" ON)
option(SNACKVERB_DSP_ONLY "Build only the JUCE-free DSP library and its tests (no plug-in, no JUCE download)" OFF)
option(SNACKVERB_COPY_AFTER_BUILD "Copy the plug-ins into the system plug-in folders after building" OFF)

#==============================================================================
# JUCE-free DSP engine: the whole reverb except Reverse's convolution.
add_library(SnackVerbDsp STATIC
    Source/dsp/ReverbCore.cpp
    Source/dsp/Engine.cpp
)
target_include_directories(SnackVerbDsp PUBLIC Source)
set_target_properties(SnackVerbDsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if (MSVC)
    target_compile_options(SnackVerbDsp PRIVATE /W4 /fp:fast)
else()
    target_compile_options(SnackVerbDsp PRIVATE -Wall -Wextra -Wshadow -Wconversion -Wno-sign-conversion)
endif()

if (SNACKVERB_DSP_ONLY)
    if (SNACKVERB_BUILD_TESTS)
        enable_testing()
        add_subdirectory(tests)
    endif()
    return()
endif()

#==============================================================================
include(FetchContent)
set(FETCHCONTENT_QUIET OFF)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(JUCE)

juce_add_plugin(SnackVerb
    COMPANY_NAME "The Snack Pack"
    BUNDLE_ID "com.thesnackpack.snackverb"
    PLUGIN_MANUFACTURER_CODE Snck
    PLUGIN_CODE SnV2
    FORMATS VST3 AU Standalone
    PRODUCT_NAME "SnackVerb"
    DESCRIPTION "A reverb with five flavours"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES Fx Reverb
    AU_MAIN_TYPE kAudioUnitType_Effect
    HARDENED_RUNTIME_ENABLED TRUE
    COPY_PLUGIN_AFTER_BUILD ${SNACKVERB_COPY_AFTER_BUILD}
)

file(GLOB SNACKVERB_FACTORY_PRESETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/Presets/*.xml)
juce_add_binary_data(SnackVerbData
    HEADER_NAME SnackVerbData.h
    NAMESPACE SnackVerbData
    SOURCES
        ${SNACKVERB_FACTORY_PRESETS}
        Assets/snackpack-logo.png
        Assets/fonts/LuckiestGuy-Regular.ttf
        Assets/fonts/Fredoka-Medium.ttf
        Assets/fonts/Fredoka-SemiBold.ttf
)
set_target_properties(SnackVerbData PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Everything the plug-in and the plug-in tests share: sources, JUCE modules
# and settings. The test executable compiles the same sources, so the tests
# exercise exactly the code that ships.
add_library(SnackVerbShared INTERFACE)
target_sources(SnackVerbShared INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/plugin/Parameters.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/plugin/ReverseEngine.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/plugin/PresetManager.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/plugin/PluginProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/Theme.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/Widgets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/Display.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/PresetBar.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/Source/gui/PluginEditor.cpp
)
target_compile_definitions(SnackVerbShared INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0
    JUCE_REPORT_APP_USAGE=0
    SNACKVERB_VERSION="${PROJECT_VERSION}"
)
target_link_libraries(SnackVerbShared INTERFACE
    SnackVerbDsp
    SnackVerbData
    juce::juce_audio_utils
    juce::juce_audio_processors
    juce::juce_dsp
    juce::juce_recommended_config_flags
    juce::juce_recommended_lto_flags
)

target_link_libraries(SnackVerb PRIVATE SnackVerbShared juce::juce_recommended_warning_flags)

configure_file(installer/windows/version.iss.in ${CMAKE_BINARY_DIR}/installer/version.iss @ONLY)
file(WRITE ${CMAKE_BINARY_DIR}/VERSION "${PROJECT_VERSION}")

if (SNACKVERB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
