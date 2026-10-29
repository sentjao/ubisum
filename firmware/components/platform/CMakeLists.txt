# The platform: the core's seams on ESP-IDF. The mappers turn the chip's and
# ESP-IDF's codes into the core's values; they need no hardware and are tested
# on the host as well, against a copy of the few ESP-IDF definitions they use
# (firmware/host/espshim).
idf_component_register(
    SRCS
        "src/NvsReadMapper.cpp"
        "src/ResetReasonMapper.cpp"
        "src/WaitTicksMapper.cpp"
        "src/WakeReasonMapper.cpp"
    INCLUDE_DIRS "include"
    REQUIRES core esp_system esp_hw_support nvs_flash
)

# A value of an ESP-IDF enum that a mapper does not handle must not compile:
# a newer ESP-IDF that adds one is caught here, not on a device.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wswitch-enum -Werror=switch-enum)
