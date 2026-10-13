# Pure business logic. No ESP-IDF dependencies on purpose: the empty
# REQUIRES / PRIV_REQUIRES keep this layer free of hardware.
idf_component_register(
    SRCS "src/StateMachine.cpp" "src/Names.cpp"
    INCLUDE_DIRS "include"
)
