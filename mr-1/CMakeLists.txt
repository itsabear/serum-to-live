cmake_minimum_required(VERSION 3.22)
project(MR1 VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 99)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(MR1_BUILD_PLUGIN "Build the MR-1 plugin and simulator (downloads JUCE)" ON)
option(MR1_BUILD_TESTS  "Build the measuring-core tests and render tool" ON)

# ---------------------------------------------------------------- measuring core
add_library(mr_dsp STATIC dsp/src/dsp.cpp)
target_include_directories(mr_dsp PUBLIC dsp/include shared/include)

# ---------------------------------------------------------------- screen renderer (plain C, shared with the firmware)
add_library(mr_render STATIC render/src/render.c render/src/font5x7.c)
target_include_directories(mr_render PUBLIC render/include shared/include)
if(NOT MSVC)
  target_link_libraries(mr_render PUBLIC m)
endif()

if(MR1_BUILD_TESTS)
  enable_testing()
  add_executable(mr_tests tests/test_dsp.cpp)
  target_link_libraries(mr_tests PRIVATE mr_dsp)
  add_test(NAME dsp COMMAND mr_tests)

  # renders every screen to PPM images from a generated test mix, no GUI needed
  add_executable(mr_render_demo tools/render_demo.cpp)
  target_link_libraries(mr_render_demo PRIVATE mr_dsp mr_render)
endif()

if(MR1_BUILD_PLUGIN)
  add_subdirectory(plugin)
endif()
