# Pure business logic. No ESP-IDF dependencies on purpose: the empty
# REQUIRES / PRIV_REQUIRES keep this layer free of hardware.
idf_component_register(
    SRCS
        "src/StateMachine.cpp"
        "src/Ctx.cpp"
        "src/Rules.cpp"
        "src/Names.cpp"
        "src/handlers/CheckHandlerBase.cpp"
        "src/handlers/CheckMovingHandler.cpp"
        "src/handlers/CheckStoppedHandler.cpp"
        "src/handlers/DepletedHandler.cpp"
        "src/handlers/GuardHandler.cpp"
        "src/handlers/IncidentHandlerBase.cpp"
        "src/handlers/IncidentMovingHandler.cpp"
        "src/handlers/IncidentStopped1MinHandler.cpp"
        "src/handlers/IncidentStoppedHandler.cpp"
        "src/handlers/InvalidPairHandler.cpp"
        "src/handlers/Select.cpp"
        "src/handlers/ServiceHandler.cpp"
        "src/handlers/SetupHandler.cpp"
        "src/handlers/TripHandlerBase.cpp"
        "src/handlers/TripMovingHandler.cpp"
        "src/handlers/TripStoppedHandler.cpp"
    INCLUDE_DIRS "include"
)

# A forgotten event in a handler's switch must not compile (spec 5.2, 11).
target_compile_options(${COMPONENT_LIB} PRIVATE -Wswitch-enum -Werror=switch-enum)
