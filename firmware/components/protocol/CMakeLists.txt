# The protocol: the wire format between the device and the cloud. Hardware-free
# like the core: no driver, no ESP-IDF call; PSA Crypto is its only crypto API,
# and on the board it comes from ESP-IDF's mbedtls component, never a second
# copy. The same files are built on the host (firmware/host/CMakeLists.txt);
# the list is in protocol_sources.cmake.
set(PROTOCOL_DIR ${CMAKE_CURRENT_LIST_DIR})
include(${PROTOCOL_DIR}/protocol_sources.cmake)

idf_component_register(
    SRCS ${PROTOCOL_THIRD_PARTY_SOURCES}
    INCLUDE_DIRS ${PROTOCOL_PUBLIC_INCLUDE_DIRS}
    PRIV_INCLUDE_DIRS ${PROTOCOL_PRIVATE_INCLUDE_DIRS}
    REQUIRES core mbedtls
)

target_compile_definitions(${COMPONENT_LIB} PUBLIC ${PROTOCOL_PUBLIC_DEFINITIONS})
