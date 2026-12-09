# The host device (FW-55, K-125): the firmware's own code as the tracker on a
# PC, for the backend's end-to-end tests and our runs before the modem. Built
# from the host build (firmware/host), with its libraries. Test keys only;
# nothing of it is in the board's build.
#
# The core assembled as app_main assembles it (D1), with the board's NVS
# stores over files (FileNvsApi), its stubs, the PC's seams (PcPlatform.h),
# TLS as the modem's (D2) and the TEST keys.
add_executable(ubisum_host_device
    main.cpp
    ControlPort.cpp
    FileNvsApi.cpp
    HostKeys.cpp
    MappedFile.cpp
    PcWorld.cpp
    TlsTransport.cpp
    ${PLATFORM_DIR}/src/LogCoreTrace.cpp
    ${PLATFORM_DIR}/src/NvsRecordLifeCounter.cpp
)
# ../main: the board's service stubs (main/stubs), the same files as app_main's.
target_include_directories(ubisum_host_device PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../main)
target_link_libraries(ubisum_host_device PRIVATE core protocol platform_nvs platform_keys mbedtls mbedx509 Threads::Threads)
if(WIN32)
    target_link_libraries(ubisum_host_device PRIVATE ws2_32)
endif()
target_compile_options(ubisum_host_device PRIVATE ${UBISUM_WARNINGS})
# The contract's TEST keys, the default for --keys.
target_compile_definitions(ubisum_host_device PRIVATE
    UBISUM_TEST_KEYS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../contracts/device/samples/protocol/v1/keys")
