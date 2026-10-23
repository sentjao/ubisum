cmake_minimum_required(VERSION 3.25)  # 3.25: CMAKE_CXX_STANDARD 26.
project(ubisum_host CXX)

# The same language standard as the target: ESP-IDF 6.1 compiles C++ with
# -std=gnu++26. Otherwise code that passes the host tests may not build
# under IDF, and the other way round (state machine spec, section 11).
# CMake does not know a C++26 flag for MSVC, so there /std:c++latest is set
# by hand: the newest standard MSVC has. The code itself needs only C++20.
if(MSVC)
    add_compile_options(/std:c++latest /Zc:__cplusplus)
else()
    if(NOT DEFINED CMAKE_CXX_STANDARD)  # Overridable for an older local compiler.
        set(CMAKE_CXX_STANDARD 26)
    endif()
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

# assert() is part of the protection in every build, the firmware included
# (spec 12.7). CMake adds NDEBUG to its release configurations, which would
# drop every assert and every death test silently; the core refuses to compile
# with NDEBUG (P9), so it is removed here for all configurations.
foreach(config RELEASE RELWITHDEBINFO MINSIZEREL)
    foreach(flag "/DNDEBUG" "-DNDEBUG")
        string(REPLACE "${flag}" "" CMAKE_CXX_FLAGS_${config} "${CMAKE_CXX_FLAGS_${config}}")
    endforeach()
endforeach()

# Sanitizers for core and tests: AddressSanitizer everywhere, plus
# UndefinedBehaviorSanitizer on GCC / Clang. Set for the whole build, so
# that GoogleTest is instrumented the same way (MSVC refuses to link mixed
# std containers otherwise).
option(UBISUM_SANITIZE "Build with sanitizers" OFF)
if(UBISUM_SANITIZE)
    if(MSVC)
        add_compile_options(/fsanitize=address /Zi)
        # /RTC1 (CMake's Debug default) cannot be combined with ASan.
        string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
    else()
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
        add_link_options(-fsanitize=address,undefined)
    endif()
endif()

# GoogleTest is fetched at configure time (needs internet once). The hash
# makes the build reproducible and protects against a substituted archive.
include(FetchContent)
FetchContent_Declare(
    googletest
    URL      https://github.com/google/googletest/archive/refs/tags/v1.15.2.zip
    URL_HASH SHA256=f179ec217f9b3b3f3c6e8b02d3e7eda997b49e4ce26d6b235c9053bec9c0bf9f
)
# Keep GoogleTest on the same C runtime as our code under MSVC.
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Warnings of our own code are errors. A switch that misses an enumerator is
# an error too: that is how handlers prove the matrix is complete
# (-Wswitch-enum; MSVC C4061 / C4062, off by default, enabled at level 4).
if(MSVC)
    # C4702 (unreachable code) fires on the return after a complete switch.
    set(UBISUM_WARNINGS /W4 /permissive- /w44061 /w44062 /wd4702 /WX)
else()
    set(UBISUM_WARNINGS -Wall -Wextra -Wswitch-enum -Werror)
endif()

# The same core sources that go into the firmware, built by the host compiler.
set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../components/core)
add_library(core
    ${CORE_DIR}/src/StateMachine.cpp
    ${CORE_DIR}/src/Ctx.cpp
    ${CORE_DIR}/src/Rules.cpp
    ${CORE_DIR}/src/Names.cpp
    ${CORE_DIR}/src/handlers/CheckHandlerBase.cpp
    ${CORE_DIR}/src/handlers/CheckMovingHandler.cpp
    ${CORE_DIR}/src/handlers/CheckStoppedHandler.cpp
    ${CORE_DIR}/src/handlers/DepletedHandler.cpp
    ${CORE_DIR}/src/handlers/GuardHandler.cpp
    ${CORE_DIR}/src/handlers/IncidentHandlerBase.cpp
    ${CORE_DIR}/src/handlers/IncidentMovingHandler.cpp
    ${CORE_DIR}/src/handlers/IncidentStopped1MinHandler.cpp
    ${CORE_DIR}/src/handlers/IncidentStoppedHandler.cpp
    ${CORE_DIR}/src/handlers/InvalidPairHandler.cpp
    ${CORE_DIR}/src/handlers/Select.cpp
    ${CORE_DIR}/src/handlers/ServiceHandler.cpp
    ${CORE_DIR}/src/handlers/SetupHandler.cpp
    ${CORE_DIR}/src/handlers/TripHandlerBase.cpp
    ${CORE_DIR}/src/handlers/TripMovingHandler.cpp
    ${CORE_DIR}/src/handlers/TripStoppedHandler.cpp
    # Event loop and scheduler (event loop spec draft 6.1).
    ${CORE_DIR}/src/loop/ActivityRegistry.cpp
    ${CORE_DIR}/src/loop/ActivitySource.cpp
    ${CORE_DIR}/src/loop/CrashGuard.cpp
    ${CORE_DIR}/src/loop/EventLoop.cpp
    ${CORE_DIR}/src/loop/FaultRecorder.cpp
    ${CORE_DIR}/src/loop/ForcedSleepPlanner.cpp
    ${CORE_DIR}/src/loop/GuardLimits.cpp
    ${CORE_DIR}/src/loop/LastSleepCheck.cpp
    ${CORE_DIR}/src/loop/RegularSleepPlanner.cpp
    ${CORE_DIR}/src/loop/SleepGate.cpp
    ${CORE_DIR}/src/loop/SleepPolicy.cpp
    ${CORE_DIR}/src/loop/TimerService.cpp
    ${CORE_DIR}/src/loop/TimerTable.cpp
)
# ETL (Embedded Template Library), header-only, a git submodule shared with the
# firmware build; its profile is ${CORE_DIR}/include/etl_profile.h.
set(ETL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/etl)
if(NOT EXISTS ${ETL_DIR}/include/etl/platform.h)
    message(FATAL_ERROR "ETL is missing: run `git submodule update --init` in the repository root")
endif()
target_include_directories(core PUBLIC ${CORE_DIR}/include PRIVATE ${CORE_DIR}/src)
target_include_directories(core SYSTEM PUBLIC ${ETL_DIR}/include)
target_compile_options(core PRIVATE ${UBISUM_WARNINGS})

# The loop stress tests use std::thread.
find_package(Threads REQUIRED)

enable_testing()
add_executable(ubisum_tests
    tests/test_types.cpp
    tests/test_matrix.cpp
    tests/test_rules.cpp
    tests/test_scenarios.cpp
    tests/test_invariants.cpp
    # Event loop and scheduler tests (event loop spec section 15).
    tests/test_timertable.cpp
    tests/test_timerservice.cpp
    tests/test_ports.cpp
    tests/test_ports_stress.cpp
    tests/test_activity.cpp
    tests/test_gate.cpp
    tests/test_gate_stress.cpp
    tests/test_forcedplanner.cpp
    tests/test_regularplanner.cpp
    tests/test_eventloop.cpp
    tests/test_faultrecorder.cpp
    tests/test_faultrecorder_stress.cpp
    tests/test_crashguard.cpp
    tests/test_policy.cpp
    tests/test_faultdetail.cpp
    tests/test_composition.cpp
)
target_include_directories(ubisum_tests PRIVATE fakes tests)
target_link_libraries(ubisum_tests PRIVATE core GTest::gtest_main Threads::Threads)
target_compile_options(ubisum_tests PRIVATE ${UBISUM_WARNINGS})

include(GoogleTest)
gtest_discover_tests(ubisum_tests)
