FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW ON
)
FetchContent_MakeAvailable(Catch2)
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(Catch)

# Both executables link the plug-in's shared-code library so they exercise the
# exact processor and DSP code that ships in the VST3.
add_executable(SnackVerbTests
    EngineTests.cpp
    ProcessorTests.cpp
    AllocationTests.cpp
    ReverseTests.cpp
    PresetTests.cpp
    EditorTests.cpp
)
target_link_libraries(SnackVerbTests PRIVATE SnackVerb SnackVerbShared Catch2::Catch2WithMain)
catch_discover_tests(SnackVerbTests DISCOVERY_MODE PRE_TEST)

add_executable(SnackVerbBenchmark Benchmark.cpp)
target_link_libraries(SnackVerbBenchmark PRIVATE SnackVerb SnackVerbShared)
