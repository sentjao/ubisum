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
        # Event loop and scheduler (event loop spec draft 6.1). Hardware-free
        # core: platform seams (IWakeSignal, IGateSync, ISleep, IWatchdog, ...)
        # are implemented elsewhere. The per-source port wiring and the part-II
        # state-machine changes are not here yet.
        "src/loop/ActivityRegistry.cpp"
        "src/loop/ActivitySource.cpp"
        "src/loop/CrashGuard.cpp"
        "src/loop/EventLoop.cpp"
        "src/loop/FaultRecorder.cpp"
        "src/loop/ForcedSleepPlanner.cpp"
        "src/loop/GuardLimits.cpp"
        "src/loop/LastSleepCheck.cpp"
        "src/loop/RegularSleepPlanner.cpp"
        "src/loop/SleepGate.cpp"
        "src/loop/SleepPolicy.cpp"
        "src/loop/TimerService.cpp"
        "src/loop/TimerTable.cpp"
    # ETL (Embedded Template Library) is header-only: a git submodule under
    # firmware/third_party/etl; its profile is include/etl_profile.h.
    INCLUDE_DIRS "include" "../../third_party/etl/include"
)

# A forgotten event in a handler's switch must not compile (spec 5.2, 11).
target_compile_options(${COMPONENT_LIB} PRIVATE -Wswitch-enum -Werror=switch-enum)
