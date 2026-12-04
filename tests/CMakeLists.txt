include(FetchContent)
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(Catch2)
include(Catch)

# DSP tests: plain C++, no JUCE.
add_executable(SnackVerbDspTests dsp/DspTests.cpp)
target_include_directories(SnackVerbDspTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(SnackVerbDspTests PRIVATE SnackVerbDsp Catch2::Catch2WithMain)
catch_discover_tests(SnackVerbDspTests DISCOVERY_MODE PRE_TEST)

if (SNACKVERB_DSP_ONLY)
    return()
endif()

# Plug-in tests: the shipping processor, presets and editor, built as a
# console app with the same JUCE modules as the plug-in.
juce_add_console_app(SnackVerbPluginTests PRODUCT_NAME "SnackVerbPluginTests")
target_sources(SnackVerbPluginTests PRIVATE
    plugin/TestMain.cpp
    plugin/ProcessorTests.cpp
    plugin/ReverseTests.cpp
    plugin/PresetTests.cpp
    plugin/EditorTests.cpp
    plugin/AllocationTests.cpp
)
target_include_directories(SnackVerbPluginTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(SnackVerbPluginTests PRIVATE SnackVerbShared Catch2::Catch2 juce::juce_recommended_warning_flags)
if (NOT MSVC)
    # The tests compare saved and restored values bit-for-bit on purpose. Set
    # per source so it comes after JUCE's warning flags on the command line.
    get_target_property(SNACKVERB_PLUGIN_TEST_SOURCES SnackVerbPluginTests SOURCES)
    list(FILTER SNACKVERB_PLUGIN_TEST_SOURCES INCLUDE REGEX "^plugin/[^/]*\\.cpp$|/tests/plugin/[^/]*\\.cpp$")
    set_source_files_properties(${SNACKVERB_PLUGIN_TEST_SOURCES} PROPERTIES COMPILE_OPTIONS -Wno-float-equal)
endif()
catch_discover_tests(SnackVerbPluginTests DISCOVERY_MODE PRE_TEST)

# CPU benchmark: per-instance cost of each flavour and mode.
juce_add_console_app(SnackVerbBenchmark PRODUCT_NAME "SnackVerbBenchmark")
target_sources(SnackVerbBenchmark PRIVATE Benchmark.cpp)
target_link_libraries(SnackVerbBenchmark PRIVATE SnackVerbShared)
