cmake_minimum_required(VERSION 3.25)
project(Lattice VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(LATTICE_BUILD_TESTS "Build unit tests" ON)
option(LATTICE_BUILD_PLUGIN "Build the JUCE plugin" ON)
option(LATTICE_BUILD_TOOLS "Build command-line tools" ON)

include(FetchContent)

add_subdirectory(dsp)

if(LATTICE_BUILD_TOOLS)
  add_subdirectory(tools/render)
endif()

if(LATTICE_BUILD_PLUGIN)
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 9.0.7
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
  add_subdirectory(plugin)
endif()

if(LATTICE_BUILD_TESTS)
  FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(Catch2)
  enable_testing()
  add_subdirectory(tests)
endif()
