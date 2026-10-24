idf_component_register(SRCS "main.cpp" "KeyCheck.cpp" "KeyStore.cpp" "ResultLog.cpp"
                       INCLUDE_DIRS "."
                       PRIV_REQUIRES bt nvs_flash console mbedtls esp_timer esp_hw_support esp_partition)
