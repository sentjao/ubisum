idf_component_register(
    SRCS "app_main.cpp"
    INCLUDE_DIRS "."
    REQUIRES core protocol platform nvs_flash esp_pm esp_app_format
)
