# The host device (FW-55, K-125): the firmware's own code as the tracker on a
# PC, for the backend's end-to-end tests and our runs before the modem. Built
# from the host build (firmware/host), with its libraries. Test keys only;
# nothing of it is in the board's build.
#
# Step (a) of K-126: the link (TLS as the modem, D2), NVS and RTC memory as
# files, the test-key signer, the real clock, the F1 session. The loop's
# registry and the session's doorbell are still the host tests' fakes; the
# control port and the real assembly come with step (b).
add_executable(ubisum_host_device
    main.cpp
    FileNumberStore.cpp
    HostKeys.cpp
    MappedFile.cpp
    TlsTransport.cpp
)
target_include_directories(ubisum_host_device PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../host/fakes)
target_link_libraries(ubisum_host_device PRIVATE core protocol platform_keys mbedtls mbedx509 Threads::Threads)
if(WIN32)
    target_link_libraries(ubisum_host_device PRIVATE ws2_32)
endif()
target_compile_options(ubisum_host_device PRIVATE ${UBISUM_WARNINGS})
# The contract's TEST keys, the default for --keys.
target_compile_definitions(ubisum_host_device PRIVATE
    UBISUM_TEST_KEYS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../../contracts/device/samples/protocol/v1/keys")
