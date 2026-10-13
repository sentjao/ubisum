cmake_minimum_required(VERSION 3.22)
project(ubisum_host CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# GoogleTest is fetched at configure time (needs internet once).
include(FetchContent)
FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
)
# Keep GoogleTest on the same C runtime as our code under MSVC.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# The same core sources that go into the firmware, built by the host compiler.
set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../components/core)
add_library(core
    ${CORE_DIR}/src/StateMachine.cpp
    ${CORE_DIR}/src/Names.cpp
)
target_include_directories(core PUBLIC ${CORE_DIR}/include)

enable_testing()
add_executable(ubisum_tests tests/test_statemachine.cpp)
target_include_directories(ubisum_tests PRIVATE fakes)
target_link_libraries(ubisum_tests PRIVATE core GTest::gtest_main)

include(GoogleTest)
gtest_discover_tests(ubisum_tests)
