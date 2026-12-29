cmake_minimum_required(VERSION 3.20)
project(greenhouse_edge_node LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(GH_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" ON)

# Strict warnings for our code; the firmware build uses the same sources with the ESP32 compiler.
add_library(gh_warnings INTERFACE)
target_compile_options(gh_warnings INTERFACE -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror)
if(GH_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# The portable core: no Arduino, no FreeRTOS.
add_library(gh_core INTERFACE)
target_include_directories(gh_core INTERFACE core/include)

include(FetchContent)
FetchContent_Declare(googletest
  URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
  URL_HASH SHA256=7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926
  DOWNLOAD_EXTRACT_TIMESTAMP ON)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()
file(GLOB GH_TESTS CONFIGURE_DEPENDS core/tests/*_test.cpp host/tests/*_test.cpp)
add_executable(core_tests ${GH_TESTS})
target_link_libraries(core_tests PRIVATE gh_core gh_warnings GTest::gtest_main)
target_compile_definitions(core_tests PRIVATE GOLDEN_RECORD="${CMAKE_SOURCE_DIR}/core/tests/golden_record.json")
include(GoogleTest)
gtest_discover_tests(core_tests)

# The node on Linux: the same core against the greenhouse model and a real MQTT broker.
add_executable(node-sim host/node_sim.cpp)
target_link_libraries(node-sim PRIVATE gh_core gh_warnings)

# Experiments (experiments/RESULTS.md).
add_executable(control-sweep host/experiments/control_sweep.cpp)
target_link_libraries(control-sweep PRIVATE gh_core gh_warnings)
