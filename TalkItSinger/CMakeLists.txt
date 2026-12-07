# TalkIt Singer: a singing instrument plugin (VST3, AU, Standalone) on the
# TalkIt_OSS engine. See docs/ARCHITECTURE.md.
#
#   cmake -S TalkItSinger -B TalkItSinger/build -DCMAKE_BUILD_TYPE=Release
#   cmake --build TalkItSinger/build --target TalkItSinger_All SingerTests SingerHostCheck -j
#   ctest --test-dir TalkItSinger/build/tests   (the engine's own tests are not built here)
cmake_minimum_required(VERSION 3.25)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(TalkItSinger VERSION 0.0.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
# Nothing of the engine leaks out of the plugin binary.
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

enable_testing()

add_subdirectory(engine)
add_subdirectory(ruvoice)
add_subdirectory(singer)
add_subdirectory(plugin)
add_subdirectory(tests)
