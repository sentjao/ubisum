cmake_minimum_required(VERSION 3.25)  # 3.25: CMAKE_CXX_STANDARD 26.
project(ubisum_host C CXX)  # C: the protocol's third-party code.

# The same language standard as the target: ESP-IDF 6.1 compiles C++ with
# -std=gnu++26. Otherwise code that passes the host tests may not build
# under IDF, and the other way round (state machine spec, section 11).
# CMake does not know a C++26 flag for MSVC, so there /std:c++latest is set
# by hand: the newest standard MSVC has. The code itself needs only C++20.
if(MSVC)
    # C++ files only: the protocol's third-party code is C.
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/std:c++latest> $<$<COMPILE_LANGUAGE:CXX>:/Zc:__cplusplus>)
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
        string(REPLACE "/RTC1" "" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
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

# Mbed TLS for the PC: the same release as the one ESP-IDF v6.1 compiles into
# the firmware (Mbed TLS 4.1.0, with its TF-PSA-Crypto 1.1.0), so the host
# tests run the board's crypto code, and the host device (FW-55, K-123) gets
# its TLS from the same library. Its own tests, programs and warnings-as-errors
# are off: it is not our code. It provides the target tfpsacrypto as before.
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(TF_PSA_CRYPTO_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    mbedtls
    URL      https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-4.1.0/mbedtls-4.1.0.tar.bz2
    URL_HASH SHA256=377a09cf8eb81b5fb2707045e5522d5489d3309fed5006c9874e60558fc81d10
    SYSTEM   # Its headers do not carry our warning flags into our files.
)
FetchContent_MakeAvailable(mbedtls)

# Warnings of our own code are errors. A switch that misses an enumerator is
# an error too: that is how keyOf() and the other exhaustive switches prove nothing is forgotten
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
    ${CORE_DIR}/src/EventKey.cpp
    ${CORE_DIR}/src/Column.cpp
    ${CORE_DIR}/src/transitions/StateActions.cpp
    ${CORE_DIR}/src/handlers/CellTable.cpp
    ${CORE_DIR}/src/handlers/CommonCells.cpp
    ${CORE_DIR}/src/handlers/SetupCells.cpp
    ${CORE_DIR}/src/handlers/GuardCells.cpp
    ${CORE_DIR}/src/handlers/CheckCells.cpp
    ${CORE_DIR}/src/handlers/TripCells.cpp
    ${CORE_DIR}/src/handlers/IncidentCells.cpp
    ${CORE_DIR}/src/handlers/ServiceCells.cpp
    ${CORE_DIR}/src/handlers/DepletedCells.cpp
    # Event loop and scheduler (event loop spec draft 6.1).
    ${CORE_DIR}/src/loop/ActivityRegistry.cpp
    ${CORE_DIR}/src/loop/ActivitySource.cpp
    ${CORE_DIR}/src/loop/CrashGuard.cpp
    ${CORE_DIR}/src/loop/EventLoop.cpp
    ${CORE_DIR}/src/loop/FaultRecordCompatibility.cpp
    ${CORE_DIR}/src/loop/FaultRecorder.cpp
    ${CORE_DIR}/src/loop/ForcedSleepPlanner.cpp
    ${CORE_DIR}/src/loop/GuardLimits.cpp
    ${CORE_DIR}/src/loop/LastSleepCheck.cpp
    ${CORE_DIR}/src/loop/RegularSleepPlanner.cpp
    ${CORE_DIR}/src/loop/SleepGate.cpp
    ${CORE_DIR}/src/loop/SleepPolicy.cpp
    ${CORE_DIR}/src/loop/StartFactsReader.cpp
    ${CORE_DIR}/src/loop/TimerService.cpp
    ${CORE_DIR}/src/loop/TimerTable.cpp
    # The command processor: the loop's command port.
    ${CORE_DIR}/src/commands/CommandProcessor.cpp
    # The time of day, from the server.
    ${CORE_DIR}/src/UtcClock.cpp
    # The numbers that never repeat, the start counter, and their copy in RTC memory.
    ${CORE_DIR}/src/numbers/BootEpoch.cpp
    ${CORE_DIR}/src/numbers/MirroredNumberStore.cpp
    ${CORE_DIR}/src/numbers/NumberBlock.cpp
    # The F1 outbox: a few items in RTC memory.
    ${CORE_DIR}/src/outbox/F1Outbox.cpp
    # The session: the failed exchanges in a row, the retry ladder.
    ${CORE_DIR}/src/session/SessionCounters.cpp
    # The two layers of the core and the start order.
    ${CORE_DIR}/src/assembly/CoreInfrastructure.cpp
    ${CORE_DIR}/src/assembly/LoopPorts.cpp
    ${CORE_DIR}/src/assembly/CoreAssembly.cpp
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

# The platform's mappers: ESP-IDF's codes into the core's values. On the host
# they build against copies of the few ESP-IDF definitions they use (espshim);
# the firmware build uses the real headers.
set(PLATFORM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../components/platform)
add_library(platform_mappers
    ${PLATFORM_DIR}/src/NvsReadMapper.cpp
    ${PLATFORM_DIR}/src/ResetReasonMapper.cpp
    ${PLATFORM_DIR}/src/WaitTicksMapper.cpp
    ${PLATFORM_DIR}/src/WakeReasonMapper.cpp
)
target_include_directories(platform_mappers PUBLIC ${PLATFORM_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/espshim)
target_link_libraries(platform_mappers PUBLIC core)
target_compile_options(platform_mappers PRIVATE ${UBISUM_WARNINGS})

# The platform's NVS stores, built on the host against the declarations in
# espshim; the store tests link the fake NVS (fakes/platform/FakeNvsApi.cpp)
# that defines the NVS functions.
add_library(platform_nvs
    ${PLATFORM_DIR}/src/NvsBindingStore.cpp
    ${PLATFORM_DIR}/src/NvsCrashCounterStore.cpp
    ${PLATFORM_DIR}/src/NvsNumberStore.cpp
    ${PLATFORM_DIR}/src/NvsSnapshotStore.cpp
)
target_link_libraries(platform_nvs PUBLIC platform_mappers)
target_compile_options(platform_nvs PRIVATE ${UBISUM_WARNINGS})

# The protocol: the same files as the firmware's component, listed once in
# protocol_sources.cmake. Two libraries: the third-party code, built without
# our warning flags and with SYSTEM include folders, so our files that include
# its headers keep their flags; and the protocol's own code, built with them.
set(PROTOCOL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../components/protocol)
include(${PROTOCOL_DIR}/protocol_sources.cmake)
add_library(protocol_third_party ${PROTOCOL_THIRD_PARTY_SOURCES})
target_include_directories(protocol_third_party SYSTEM PUBLIC ${PROTOCOL_PUBLIC_INCLUDE_DIRS})
target_include_directories(protocol_third_party PRIVATE ${PROTOCOL_PRIVATE_INCLUDE_DIRS})
target_compile_definitions(protocol_third_party PUBLIC ${PROTOCOL_PUBLIC_DEFINITIONS})
target_link_libraries(protocol_third_party PUBLIC tfpsacrypto)
add_library(protocol ${PROTOCOL_SOURCES})
target_include_directories(protocol PUBLIC ${PROTOCOL_INCLUDE_DIRS})
target_link_libraries(protocol PUBLIC core protocol_third_party)
target_compile_options(protocol PRIVATE ${UBISUM_WARNINGS})

# The platform's seams of the envelope: the device key's signer and the cloud
# key store, over PSA and the fake NVS. The device identity needs the chip and
# is not built here.
add_library(platform_keys
    ${PLATFORM_DIR}/src/NvsCloudKeyStore.cpp
    ${PLATFORM_DIR}/src/PsaSigner.cpp
)
target_link_libraries(platform_keys PUBLIC platform_mappers protocol)
target_compile_options(platform_keys PRIVATE ${UBISUM_WARNINGS})

# The loop stress tests use std::thread.
find_package(Threads REQUIRED)

enable_testing()
add_executable(ubisum_tests
    tests/unittests/test_types.cpp
    tests/unittests/test_matrix.cpp
    tests/unittests/test_rules.cpp
    tests/unittests/test_scenarios.cpp
    tests/unittests/test_invariants.cpp
    # The table machine (table document, draft 3): kept behaviour and dispatch.
    tests/unittests/test_movement.cpp
    tests/unittests/test_dispatch.cpp
    # Event loop and scheduler tests (event loop spec section 15).
    tests/unittests/test_timertable.cpp
    tests/unittests/test_timerservice.cpp
    tests/unittests/test_ports.cpp
    tests/unittests/test_ports_stress.cpp
    tests/unittests/test_sourceports.cpp
    tests/unittests/test_activity.cpp
    tests/unittests/test_gate.cpp
    tests/unittests/test_gate_stress.cpp
    tests/unittests/test_forcedplanner.cpp
    tests/unittests/test_regularplanner.cpp
    tests/unittests/test_eventloop.cpp
    tests/unittests/test_commandprocessor.cpp
    tests/unittests/test_utcclock.cpp
    tests/unittests/test_numbers.cpp
    tests/unittests/test_mirrorednumbers.cpp
    tests/unittests/test_f1outbox.cpp
    tests/unittests/test_sessioncounters.cpp
    tests/unittests/test_faultrecordcompatibility.cpp
    tests/unittests/test_faultrecorder.cpp
    tests/unittests/test_faultreportcells.cpp
    tests/unittests/test_faultrecorder_stress.cpp
    tests/unittests/test_loadresult.cpp
    tests/unittests/test_crashguard.cpp
    tests/unittests/test_startfacts.cpp
    tests/unittests/test_policy.cpp
    tests/unittests/test_faultdetail.cpp
    # Integration tests: the real core pieces wired together, only the
    # outside world (flash, RTC, radio, clock) faked.
    tests/integrationtests/test_heartbeat.cpp
    tests/integrationtests/test_composition.cpp
    tests/integrationtests/test_assembly.cpp
    tests/integrationtests/test_faultreport.cpp
    tests/integrationtests/test_processes.cpp
    tests/integrationtests/test_loopstories.cpp
    tests/integrationtests/test_startorder.cpp
    tests/integrationtests/test_startpath.cpp
    # The platform's mappers, without ESP-IDF.
    tests/platformtests/test_mappers.cpp
    # The platform's NVS stores over a fake NVS.
    tests/platformtests/test_nvsstores.cpp
    # The device key's signer and the cloud key store, over PSA and the fake NVS.
    tests/platformtests/test_keys.cpp
    fakes/platform/FakeNvsApi.cpp
    # The protocol's unit tests.
    tests/protocoltests/test_enummappers.cpp
    tests/protocoltests/test_faultdetailmapper.cpp
    tests/protocoltests/test_protocollimits.cpp
    tests/protocoltests/test_itemmapper.cpp
    tests/protocoltests/test_batchwriter.cpp
    tests/protocoltests/test_requiredfields.cpp
    tests/protocoltests/test_observationage.cpp
    tests/protocoltests/test_envelopewriter.cpp
    tests/protocoltests/test_envelopereader.cpp
    tests/protocoltests/test_versionreader.cpp
    tests/protocoltests/test_replyreader.cpp
    tests/protocoltests/test_replyfaultcounter.cpp
    tests/protocoltests/test_replycommands.cpp
    tests/protocoltests/test_replyapplier.cpp
    tests/protocoltests/test_replydelivery.cpp
    tests/protocoltests/test_batchdesk.cpp
    tests/protocoltests/test_session.cpp
)
target_include_directories(ubisum_tests PRIVATE fakes tests/unittests)
# White-box tests of the dispatch (test_dispatch.cpp) see the core's private headers.
target_include_directories(ubisum_tests PRIVATE ${CORE_DIR}/src)
target_link_libraries(ubisum_tests PRIVATE core platform_mappers platform_nvs platform_keys protocol GTest::gtest_main Threads::Threads)
target_compile_options(ubisum_tests PRIVATE ${UBISUM_WARNINGS})
# The contract's samples: the protocol's tests read the vectors and the test keys from there.
target_compile_definitions(ubisum_tests PRIVATE
    UBISUM_PROTOCOL_SAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../contracts/device/samples/protocol/v1")

include(GoogleTest)
gtest_discover_tests(ubisum_tests)

# The device on the PC (K-119): the F1 session and its desks against a server
# over plain HTTP (contracts/device/tools/test_server.py, later the backend).
# Not a ctest test: it needs a server running.
add_executable(ubisum_pc_device
    pcdevice/HttpTransport.cpp
    pcdevice/pc_device.cpp
)
target_include_directories(ubisum_pc_device PRIVATE fakes tests/unittests tests/protocoltests pcdevice)
target_link_libraries(ubisum_pc_device PRIVATE core platform_keys protocol GTest::gtest_main Threads::Threads)
if(WIN32)
    target_link_libraries(ubisum_pc_device PRIVATE ws2_32)
    # getenv reads the server's address; nothing here needs _dupenv_s.
    target_compile_definitions(ubisum_pc_device PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
target_compile_options(ubisum_pc_device PRIVATE ${UBISUM_WARNINGS})
target_compile_definitions(ubisum_pc_device PRIVATE
    UBISUM_PROTOCOL_SAMPLES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../contracts/device/samples/protocol/v1")

# Build-time checks of the machine's tables (table document, draft 3, section
# 5). Each target breaks a small table in one way and is never part of the
# normal build; its test builds it and expects the build to fail WITH the
# problem named in the compiler's message -- a failure for another reason does
# not pass. TableCheck.Valid builds the unbroken table: the harness works.
# The tests build in this build tree, so they take one lock and run one by one.
set(UBISUM_TABLE_CHECKS
    "Valid|"
    "MissingRow|BAD_MISSING"
    "DuplicateRow|BAD_DUPLICATE"
    "EmptyCell|BAD_EMPTY"
    "BadKey|BAD_KEY"
)
foreach(check IN LISTS UBISUM_TABLE_CHECKS)
    string(REPLACE "|" ";" parts "${check}")
    list(GET parts 0 problem)
    list(LENGTH parts n)
    set(define "")
    if(n GREATER 1)
        list(GET parts 1 define)
    endif()
    set(target table_check_${problem})
    add_executable(${target} EXCLUDE_FROM_ALL tests/unittests/table_check/table_check.cpp)
    target_include_directories(${target} PRIVATE ${CORE_DIR}/src)
    target_compile_options(${target} PRIVATE ${UBISUM_WARNINGS})
    if(define)
        target_compile_definitions(${target} PRIVATE ${define})
    endif()
    add_test(NAME TableCheck.${problem}
             COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target ${target} --config $<CONFIG>)
    if(define)
        set_tests_properties(TableCheck.${problem} PROPERTIES
            PASS_REGULAR_EXPRESSION "Problem::${problem}"
            RESOURCE_LOCK ubisum_build_tree)
    else()
        set_tests_properties(TableCheck.${problem} PROPERTIES RESOURCE_LOCK ubisum_build_tree)
    endif()
endforeach()
