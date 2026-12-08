# The platform: the core's seams on ESP-IDF, each class knowing one part of
# it. The mappers turn the chip's and ESP-IDF's codes into the core's values;
# they need no hardware and are tested on the host as well, against a copy of
# the few ESP-IDF definitions they use (firmware/host/espshim).
idf_component_register(
    SRCS
        # The mappers: no hardware, tested on the host too.
        "src/NvsReadMapper.cpp"
        "src/ResetReasonMapper.cpp"
        "src/WaitTicksMapper.cpp"
        "src/WakeReasonMapper.cpp"
        # The seams of the core on ESP-IDF.
        "src/EspChipStartReasons.cpp"
        "src/EspClock.cpp"
        "src/EspDeepSleep.cpp"
        "src/EspGateSync.cpp"
        "src/EspLog.cpp"
        "src/EspMutex.cpp"
        "src/EspRandomSource.cpp"
        "src/EspWakeSignal.cpp"
        "src/EspWatchdog.cpp"
        "src/LogCoreTrace.cpp"
        "src/NvsBindingStore.cpp"
        "src/NvsCrashCounterStore.cpp"
        "src/NvsNumberStore.cpp"
        "src/NvsRecordLifeCounter.cpp"
        "src/NvsSnapshotStore.cpp"
        "src/PlatformLine.cpp"
        # The device's identity and the keys: the protocol's seams over PSA.
        "src/DeviceIdentity.cpp"
        "src/NvsCloudKeyStore.cpp"
        "src/PsaSigner.cpp"
        "src/TrustPartition.cpp"
    INCLUDE_DIRS "include"
    REQUIRES core protocol mbedtls bootloader_support esp_system esp_hw_support nvs_flash app_update esp_app_format
             freertos log
)

# A value of an ESP-IDF enum that a mapper does not handle must not compile:
# a newer ESP-IDF that adds one is caught here, not on a device.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wswitch-enum -Werror=switch-enum)
